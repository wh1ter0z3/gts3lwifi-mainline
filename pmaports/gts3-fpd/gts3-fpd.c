// SPDX-License-Identifier: GPL-2.0-or-later
/*
 * gts3-fpd: the Galaxy Tab S3's fingerprint sensor for Linux.
 *
 * Samsung's Android fingerprint HAL (fingerprint.default.so ->
 * libbauthserver -> the dualfp TrustZone app) runs here through libhybris,
 * in a process of its own (the HAL ends its process when it is closed, and
 * libhybris doesn't belong inside fprintd). libfprint's samsung-tz driver
 * talks to it over a UNIX socket, one client at a time, in text lines:
 *
 *   client: ENROLL | IDENTIFY | LIST | DELETE <fid> | CANCEL
 *   daemon: ACQUIRED <code> | ENROLL <fid> <samples left> | MATCH <fid> |
 *           NOMATCH | LIST [<fid>...] | DELETED <fid> | ERROR <code> | OK
 *
 * Templates stay inside TrustZone; a finger is known by the HAL's id (fid).
 * Enrolment needs a hardware auth token for the HAL's challenge, which the
 * TrustZone gatekeeper signs after checking a secret: Android's lock screen
 * PIN there, a random device secret here (fprintd and polkit already decide
 * who may enrol).
 *
 * The HAL calls back on its own (bionic) threads, where musl's thread state
 * isn't valid: the callback only copies the message into a pipe with a raw
 * system call, and everything else happens on the main thread.
 */
#define _GNU_SOURCE
#include <dlfcn.h>
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <stdarg.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <sys/un.h>
#include <syslog.h>
#include <unistd.h>

#define SOCK_PATH	"/run/gts3-fpd.sock"
#define ENV_FILE	"/run/gts3-fpd.env"
#define STORE		"/data/vendor/biometrics/fp/User_0"
#define GK_DIR		"/data/vendor/biometrics/gts3-fpd"
#define GK_SECRET	GK_DIR "/gk.secret"
#define GK_HANDLE	GK_DIR "/gk.handle"
#define ENROLL_TIMEOUT	60	/* s, the HAL's own enrolment timeout */

/* ---- Android 9 hardware/hardware.h, fingerprint.h, gatekeeper.h (LP64) ---- */

struct hw_module_t;
struct hw_device_t;
typedef struct {
	int (*open)(const struct hw_module_t *module, const char *id,
		    struct hw_device_t **device);
} hw_module_methods_t;
typedef struct hw_module_t {
	uint32_t tag;
	uint16_t module_api_version, hal_api_version;
	const char *id, *name, *author;
	hw_module_methods_t *methods;
	void *dso;
	uint64_t reserved[32 - 7];
} hw_module_t;
typedef struct hw_device_t {
	uint32_t tag, version;
	hw_module_t *module;
	uint64_t reserved[12];
	int (*close)(struct hw_device_t *device);
} hw_device_t;

enum {
	FP_ERROR = -1,
	FP_ACQUIRED = 1,
	FP_ENROLLING = 3,
	FP_REMOVED = 4,
	FP_AUTHENTICATED = 5,
	FP_ENUMERATING = 6,
};
typedef struct { uint32_t gid, fid; } fp_finger_t;
typedef struct {
	int32_t type;
	union {
		int32_t error;
		struct { fp_finger_t finger; uint32_t remaining; uint64_t msg; } enroll;
		struct { fp_finger_t finger; uint32_t remaining; } removed, enumerated;
		struct { int32_t info; } acquired;
		struct { fp_finger_t finger; uint8_t hat[69]; } authenticated;
	} data;
} fp_msg_t;
typedef void (*fp_notify_t)(const fp_msg_t *msg);
typedef struct fp_device {
	hw_device_t common;
	fp_notify_t notify;
	int (*set_notify)(struct fp_device *dev, fp_notify_t notify);
	uint64_t (*pre_enroll)(struct fp_device *dev);
	int (*enroll)(struct fp_device *dev, const uint8_t *hat, uint32_t gid,
		      uint32_t timeout_sec);
	int (*post_enroll)(struct fp_device *dev);
	uint64_t (*get_authenticator_id)(struct fp_device *dev);
	int (*cancel)(struct fp_device *dev);
	int (*enumerate)(struct fp_device *dev);
	int (*remove)(struct fp_device *dev, uint32_t gid, uint32_t fid);
	int (*set_active_group)(struct fp_device *dev, uint32_t gid,
				const char *store_path);
	int (*authenticate)(struct fp_device *dev, uint64_t operation_id,
			    uint32_t gid);
	void *reserved[4];
} fp_device_t;

typedef struct gk_device {
	hw_device_t common;
	int (*enroll)(const struct gk_device *dev, uint32_t uid,
		      const uint8_t *cur_handle, uint32_t cur_handle_len,
		      const uint8_t *cur_pw, uint32_t cur_pw_len,
		      const uint8_t *new_pw, uint32_t new_pw_len,
		      uint8_t **handle, uint32_t *handle_len);
	int (*verify)(const struct gk_device *dev, uint32_t uid,
		      uint64_t challenge, const uint8_t *handle,
		      uint32_t handle_len, const uint8_t *pw, uint32_t pw_len,
		      uint8_t **token, uint32_t *token_len, int *reenroll);
	int (*delete_user)(const struct gk_device *dev, uint32_t uid);
	int (*delete_all_users)(const struct gk_device *dev);
} gk_device_t;

/* ---- state ---- */

static void *(*a_dlopen)(const char *, int);
static void *(*a_dlsym)(void *, const char *);
static fp_device_t *fp;
static gk_device_t *gk;
static int msg_pipe[2];
static int client = -1;

enum op { OP_NONE, OP_ENROLL, OP_IDENTIFY, OP_LIST };
static enum op op = OP_NONE;
static uint32_t list[64];
static unsigned int nlist;
static int enroll_open;	/* pre_enroll'd, post_enroll still due */

/* As Android does: post_enroll once the enrolment has ended (completed,
 * or ended by an error such as "canceled"), never during one */
static void end_enroll(void)
{
	if (enroll_open) {
		fp->post_enroll(fp);
		enroll_open = 0;
	}
}

static void logm(int prio, const char *fmt, ...)
{
	va_list ap;

	va_start(ap, fmt);
	vsyslog(prio, fmt, ap);
	va_end(ap);
}

/* write(2) without libc: safe on the HAL's bionic threads */
static long raw_write(int fd, const void *buf, unsigned long len)
{
	register long x0 __asm__("x0") = fd;
	register long x1 __asm__("x1") = (long)buf;
	register long x2 __asm__("x2") = len;
	register long x8 __asm__("x8") = SYS_write;

	__asm__ volatile("svc #0" : "+r"(x0) : "r"(x1), "r"(x2), "r"(x8) : "memory");
	return x0;
}

static void hal_notify(const fp_msg_t *m)
{
	raw_write(msg_pipe[1], m, sizeof(*m));
}

static void reply(const char *fmt, ...)
{
	char line[256];
	va_list ap;
	int n;

	if (client < 0)
		return;
	va_start(ap, fmt);
	n = vsnprintf(line, sizeof(line) - 1, fmt, ap);
	va_end(ap);
	if (n < 0)
		return;
	if (n > (int)sizeof(line) - 2)
		n = sizeof(line) - 2;
	line[n++] = '\n';
	if (send(client, line, n, MSG_NOSIGNAL) < 0) {
		close(client);
		client = -1;
	}
}

/* ---- the gatekeeper's token for an enrolment challenge ---- */

static int read_file(const char *path, uint8_t *buf, size_t max, size_t *len)
{
	FILE *f = fopen(path, "rb");

	if (!f)
		return -1;
	*len = fread(buf, 1, max, f);
	fclose(f);
	return *len ? 0 : -1;
}

static int write_file(const char *path, const uint8_t *buf, size_t len)
{
	char tmp[256];
	FILE *f;
	int fd;

	snprintf(tmp, sizeof(tmp), "%s.new", path);
	fd = open(tmp, O_WRONLY | O_CREAT | O_TRUNC, 0600);
	if (fd < 0)
		return -1;
	f = fdopen(fd, "wb");
	if (!f || fwrite(buf, 1, len, f) != len || fflush(f) || fsync(fd)) {
		if (f)
			fclose(f);
		return -1;
	}
	fclose(f);
	return rename(tmp, path);
}

static int gk_token(uint64_t challenge, uint8_t hat[69])
{
	uint8_t secret[32], hbuf[512], *handle = hbuf, *tok = NULL;
	size_t slen = 0, hlen = 0;
	uint32_t newlen = 0, tlen = 0;
	int ret, reenroll = 0;

	mkdir(GK_DIR, 0700);
	if (read_file(GK_SECRET, secret, sizeof(secret), &slen)) {
		int fd = open("/dev/urandom", O_RDONLY);

		if (fd < 0 || read(fd, secret, sizeof(secret)) != sizeof(secret))
			return -1;
		close(fd);
		slen = sizeof(secret);
		if (write_file(GK_SECRET, secret, slen))
			return -1;
		unlink(GK_HANDLE);
	}
	if (read_file(GK_HANDLE, hbuf, sizeof(hbuf), &hlen)) {
		uint8_t *h = NULL;

		ret = gk->enroll(gk, 0, NULL, 0, NULL, 0, secret, slen, &h, &newlen);
		if (ret || !h || newlen > sizeof(hbuf)) {
			logm(LOG_ERR, "gatekeeper enroll: %d", ret);
			return -1;
		}
		memcpy(hbuf, h, newlen);
		hlen = newlen;
		if (write_file(GK_HANDLE, hbuf, hlen))
			return -1;
	}
	ret = gk->verify(gk, 0, challenge, handle, hlen, secret, slen, &tok,
			 &tlen, &reenroll);
	if (ret || !tok || tlen != 69) {
		logm(LOG_ERR, "gatekeeper verify: %d (token %u bytes)", ret, tlen);
		return -1;
	}
	memcpy(hat, tok, 69);
	return 0;
}

/* ---- HAL messages (main thread) ---- */

static void handle_msg(const fp_msg_t *m)
{
	switch (m->type) {
	case FP_ACQUIRED:
		if (op == OP_ENROLL || op == OP_IDENTIFY)
			reply("ACQUIRED %d", m->data.acquired.info);
		break;
	case FP_ENROLLING:
		if (op != OP_ENROLL)
			break;
		reply("ENROLL %u %u", m->data.enroll.finger.fid,
		      m->data.enroll.remaining);
		if (!m->data.enroll.remaining) {
			end_enroll();
			op = OP_NONE;
		}
		break;
	case FP_AUTHENTICATED:
		if (op != OP_IDENTIFY)
			break;
		/* one attempt per request, as libfprint expects */
		if (m->data.authenticated.finger.fid)
			reply("MATCH %u", m->data.authenticated.finger.fid);
		else
			reply("NOMATCH");
		op = OP_NONE;
		fp->cancel(fp);
		break;
	case FP_ENUMERATING:
		if (op != OP_LIST)
			break;
		if (m->data.enumerated.finger.fid && nlist < 64)
			list[nlist++] = m->data.enumerated.finger.fid;
		if (!m->data.enumerated.remaining) {
			char line[256];
			int n = snprintf(line, sizeof(line), "LIST");
			unsigned int i;

			for (i = 0; i < nlist && n < (int)sizeof(line) - 12; i++)
				n += snprintf(line + n, sizeof(line) - n, " %u", list[i]);
			reply("%s", line);
			op = OP_NONE;
		}
		break;
	case FP_REMOVED:
		reply("DELETED %u", m->data.removed.finger.fid);
		break;
	case FP_ERROR:
		end_enroll();
		/* 5 = canceled: ours, after a result or on request */
		if (m->data.error == 5 && op == OP_NONE)
			break;
		reply("ERROR %d", m->data.error);
		op = OP_NONE;
		break;
	}
}

/* ---- client requests ---- */

static void handle_cmd(char *line)
{
	uint8_t hat[69];
	int ret;

	line[strcspn(line, "\r\n")] = 0;
	if (!strcmp(line, "CANCEL")) {
		op = OP_NONE;
		fp->cancel(fp);
		reply("OK");
	} else if (op != OP_NONE) {
		reply("ERROR busy");
	} else if (!strcmp(line, "ENROLL")) {
		uint64_t challenge;

		end_enroll();	/* an earlier one the HAL never confirmed ended */
		challenge = fp->pre_enroll(fp);
		enroll_open = 1;
		if (gk_token(challenge, hat)) {
			end_enroll();
			reply("ERROR token");
			return;
		}
		op = OP_ENROLL;
		ret = fp->enroll(fp, hat, 0, ENROLL_TIMEOUT);
		if (ret) {
			op = OP_NONE;
			end_enroll();
			reply("ERROR %d", ret);
		}
	} else if (!strcmp(line, "IDENTIFY")) {
		op = OP_IDENTIFY;
		ret = fp->authenticate(fp, 0, 0);
		if (ret) {
			op = OP_NONE;
			reply("ERROR %d", ret);
		}
	} else if (!strcmp(line, "LIST")) {
		nlist = 0;
		op = OP_LIST;
		ret = fp->enumerate(fp);
		if (ret) {
			op = OP_NONE;
			reply("ERROR %d", ret);
		}
	} else if (!strncmp(line, "DELETE ", 7)) {
		ret = fp->remove(fp, 0, strtoul(line + 7, NULL, 10));
		if (ret)
			reply("ERROR %d", ret);
	} else {
		reply("ERROR unknown");
	}
}

/* ---- setup ---- */

/* systemd's sd_notify("READY=1"), without libsystemd (Type=notify) */
static void notify_ready(void)
{
	const char *path = getenv("NOTIFY_SOCKET");
	struct sockaddr_un sa = { .sun_family = AF_UNIX };
	socklen_t len;
	int fd;

	if (!path || (path[0] != '/' && path[0] != '@') ||
	    strlen(path) >= sizeof(sa.sun_path))
		return;
	strcpy(sa.sun_path, path);
	if (path[0] == '@')
		sa.sun_path[0] = 0;	/* abstract */
	len = offsetof(struct sockaddr_un, sun_path) + strlen(path);
	fd = socket(AF_UNIX, SOCK_DGRAM | SOCK_CLOEXEC, 0);
	if (fd < 0)
		return;
	sendto(fd, "READY=1", 7, MSG_NOSIGNAL, (struct sockaddr *)&sa, len);
	close(fd);
}

static void *hal_module(const char *lib, const char *id, hw_device_t **dev)
{
	void *h = a_dlopen(lib, 2 /* RTLD_NOW */);
	hw_module_t *m = h ? a_dlsym(h, "HMI") : NULL;

	if (!m || !m->methods || m->methods->open(m, id, dev)) {
		logm(LOG_ERR, "%s: cannot open", lib);
		return NULL;
	}
	m->dso = h;
	return *dev;
}

int main(void)
{
	struct sockaddr_un sa = { .sun_family = AF_UNIX };
	char buf[512];
	size_t blen = 0;
	hw_device_t *dev;
	void *h;
	int srv;

	openlog("gts3-fpd", LOG_PID | LOG_PERROR, LOG_DAEMON);
	signal(SIGPIPE, SIG_IGN);

	h = dlopen("libhybris-common.so.1", RTLD_NOW);
	if (h) {
		a_dlopen = dlsym(h, "android_dlopen");
		a_dlsym = dlsym(h, "android_dlsym");
	}
	if (!a_dlopen || !a_dlsym) {
		logm(LOG_ERR, "libhybris: %s", dlerror());
		return 1;
	}
	if (pipe2(msg_pipe, O_CLOEXEC))
		return 1;
	fp = hal_module("fingerprint.default.so", "fingerprint", &dev);
	if (!fp)
		return 1;
	gk = hal_module("gatekeeper.mdfpp.so", "gatekeeper", &dev);
	if (!gk)
		return 1;
	fp->set_notify(fp, hal_notify);
	mkdir("/data/vendor", 0700);
	mkdir("/data/vendor/biometrics", 0700);
	mkdir("/data/vendor/biometrics/fp", 0700);
	mkdir(STORE, 0700);
	if (fp->set_active_group(fp, 0, STORE)) {
		logm(LOG_ERR, "set_active_group failed");
		return 1;
	}

	srv = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
	strcpy(sa.sun_path, SOCK_PATH);
	unlink(SOCK_PATH);
	if (srv < 0 || bind(srv, (struct sockaddr *)&sa, sizeof(sa)) ||
	    chmod(SOCK_PATH, 0600) || listen(srv, 1)) {
		logm(LOG_ERR, "%s: %s", SOCK_PATH, strerror(errno));
		return 1;
	}
	/* fprintd (its drop-in reads this) finds the sensor through libfprint's
	 * samsung_tz driver only while we are up */
	{
		FILE *f = fopen(ENV_FILE, "w");

		if (f) {
			fprintf(f, "FP_SAMSUNG_TZ=%s\n", SOCK_PATH);
			fclose(f);
		}
	}
	logm(LOG_INFO, "ready on %s", SOCK_PATH);
	notify_ready();

	for (;;) {
		struct pollfd p[3] = {
			{ .fd = msg_pipe[0], .events = POLLIN },
			{ .fd = srv, .events = POLLIN },
			{ .fd = client, .events = POLLIN },
		};

		if (poll(p, client >= 0 ? 3 : 2, -1) < 0) {
			if (errno == EINTR)
				continue;
			return 1;
		}
		if (p[0].revents & POLLIN) {
			fp_msg_t m;

			if (read(msg_pipe[0], &m, sizeof(m)) == sizeof(m))
				handle_msg(&m);
		}
		if (p[1].revents & POLLIN) {
			int c = accept4(srv, NULL, NULL, SOCK_CLOEXEC);

			if (c >= 0 && client >= 0) {
				/* one client: a new one replaces the old */
				close(client);
				if (op != OP_NONE) {
					op = OP_NONE;
					fp->cancel(fp);
				}
			}
			client = c;
			blen = 0;
		}
		if (client >= 0 && (p[2].revents & (POLLIN | POLLHUP))) {
			ssize_t n = recv(client, buf + blen, sizeof(buf) - 1 - blen, 0);
			char *nl;

			if (n <= 0) {
				close(client);
				client = -1;
				if (op != OP_NONE) {
					op = OP_NONE;
					fp->cancel(fp);
				}
				continue;
			}
			blen += n;
			buf[blen] = 0;
			while ((nl = strchr(buf, '\n'))) {
				*nl = 0;
				handle_cmd(buf);
				blen -= nl + 1 - buf;
				memmove(buf, nl + 1, blen + 1);
			}
			if (blen >= sizeof(buf) - 1)
				blen = 0;
		}
	}
}
