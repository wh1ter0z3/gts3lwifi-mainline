/*
 * Secure video, gate 3: Venus decodes from protected input into protected
 * output. Needs qcom_cp_heap.test=1 (/dev/qcom_cp_test): each access unit of
 * an Annex B H.264 stream is written into a qcom,cp-bitstream buffer before
 * TrustZone gets it; the frames land in qcom,cp-pixel buffers, one per
 * frame (never reused: the firmware may still read references); after both
 * queues stop, every frame buffer is revealed (given back to HLOS) and its
 * visible NV12 written to <out.yuv>, to compare with a software decode.
 *   secdec-test <stream.h264> <frames> <out.yuv> [/dev/videoN]
 * Test tool, never for protected content.
 */
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>
#include <linux/videodev2.h>

struct cp_alloc { uint32_t vmid; int32_t fd; uint64_t len; };
struct cp_fill { int32_t fd; uint32_t pad; uint64_t data; uint64_t len; };
#define CP_ALLOC _IOWR('Q', 0x40, struct cp_alloc)
#define CP_FILL _IOW('Q', 0x41, struct cp_fill)
#define CP_REVEAL _IOW('Q', 0x42, int32_t)
struct heap_alloc { uint64_t len; uint32_t fd; uint32_t fd_flags; uint64_t heap_flags; };
#define HEAP_ALLOC _IOWR('H', 0x0, struct heap_alloc)
#define CID_SECURE (V4L2_CID_CODEC_BASE | 0x2000)
#define IN_SIZE (1 << 20)

static int vfd, tfd;

static int xioctl(int fd, unsigned long req, void *arg)
{
	int r;
	do r = ioctl(fd, req, arg); while (r < 0 && errno == EINTR);
	return r;
}

#define CHECK(x) do { if ((x) < 0) { fprintf(stderr, "%s:%d %s: %s\n", __FILE__, __LINE__, #x, strerror(errno)); exit(1); } } while (0)

#define CID_CODEC_CONFIG (V4L2_CID_CODEC_BASE | 0x2001)

static void q_buf(unsigned int type, unsigned int idx, int fd, unsigned int used, unsigned int len)
{
	struct v4l2_plane pl = { .bytesused = used, .length = len, .m.fd = fd };
	struct v4l2_buffer b = { .type = type, .memory = V4L2_MEMORY_DMABUF, .index = idx,
				 .m.planes = &pl, .length = 1 };
	CHECK(xioctl(vfd, VIDIOC_QBUF, &b));
}

/* an input buffer; parameter sets flagged first */
static void qin(unsigned int idx, int fd, unsigned int used, int codec_config)
{
	if (codec_config) {
		struct v4l2_control c = { .id = CID_CODEC_CONFIG, .value = 1 };
		CHECK(xioctl(vfd, VIDIOC_S_CTRL, &c));
	}
	q_buf(V4L2_BUF_TYPE_VIDEO_OUTPUT_MPLANE, idx, fd, used, IN_SIZE);
}

static int dq_buf(unsigned int type, unsigned int *idx, unsigned int *flags)
{
	struct v4l2_plane pl = {};
	struct v4l2_buffer b = { .type = type, .memory = V4L2_MEMORY_DMABUF, .m.planes = &pl, .length = 1 };

	if (xioctl(vfd, VIDIOC_DQBUF, &b) < 0)
		return -errno;
	*idx = b.index;
	if (flags)
		*flags = b.flags;
	return 0;
}

int main(int argc, char **argv)
{
	const char *dev = argc > 4 ? argv[4] : NULL;
	int nframes, i, sfd, hfd, ofd, nau = 0;
	unsigned char *s, *aus[512], csd[512] = { 0 };
	size_t aul[512];
	struct stat st;

	setvbuf(stdout, NULL, _IONBF, 0);
	if (argc < 4) {
		fprintf(stderr, "usage: secdec-test <stream.h264> <frames> <out.yuv> [/dev/videoN]\n");
		return 1;
	}
	nframes = atoi(argv[2]);

	/* access units: split at the access unit delimiters (00 00 00 01 09) */
	sfd = open(argv[1], O_RDONLY);
	CHECK(sfd);
	fstat(sfd, &st);
	s = malloc(st.st_size);
	CHECK(read(sfd, s, st.st_size));
	for (off_t p = 0; p + 4 < st.st_size; p++)
		if (!s[p] && !s[p + 1] && !s[p + 2] && s[p + 3] == 1 && (s[p + 4] & 0x1f) == 9) {
			if (nau && nau < 512)
				aul[nau - 1] = s + p - aus[nau - 1];
			if (nau < 512)
				aus[nau++] = s + p;
		}
	aul[nau - 1] = s + st.st_size - aus[nau - 1];
	printf("%d access units\n", nau);

	/*
	 * CSDSPLIT=1: like Android's codecs, the parameter sets of the first
	 * access unit go first, each in a buffer of its own flagged as codec
	 * config (Venus's "Next Input Is Codec Config"), then the rest of it.
	 */
	if (getenv("CSDSPLIT")) {
		unsigned char *a = aus[0], *rest = malloc(aul[0]);
		size_t n = aul[0], rl = 0, i = 0;
		unsigned char *sets[2]; size_t setl[2]; int ns = 0;
		while (i < n) {
			/* this NAL: its start code (3 or 4 bytes) up to the next one */
			size_t h = i + (a[i + 2] == 1 ? 3 : 4), j = h;
			while (j + 2 < n && !(!a[j] && !a[j + 1] && a[j + 2] == 1))
				j++;
			if (j + 2 >= n)
				j = n;
			else if (j > h && !a[j - 1])
				j--;	/* a 4-byte start code's leading zero */
			int t = a[h] & 0x1f;
			if ((t == 7 || t == 8) && ns < 2) {
				sets[ns] = a + i; setl[ns++] = j - i;
			} else {
				memcpy(rest + rl, a + i, j - i); rl += j - i;
			}
			i = j;
		}
		/* CSDSPLIT=2: both parameter sets in one flagged buffer */
		if (ns == 2 && !strcmp(getenv("CSDSPLIT"), "2")) {
			unsigned char *j = malloc(setl[0] + setl[1]);
			memcpy(j, sets[0], setl[0]); memcpy(j + setl[0], sets[1], setl[1]);
			sets[0] = j; setl[0] += setl[1]; setl[1] = 0; ns = 1;
		}
		memmove(aus + ns, aus, nau * sizeof(*aus));
		memmove(aul + ns, aul, nau * sizeof(*aul));
		for (int k = 0; k < ns; k++) { aus[k] = sets[k]; aul[k] = setl[k]; csd[k] = 1; }
		aus[ns] = rest; aul[ns] = rl;
		nau += ns;
		printf("CSDSPLIT: %d parameter set buffers (%zu, %zu bytes), first picture %zu bytes\n",
		       ns, setl[0], ns > 1 ? setl[1] : 0, rl);
	}

	/* the decoder */
	if (!dev) {
		static char path[32];
		for (i = 0; i < 16; i++) {
			struct v4l2_capability cap;
			int fd;
			snprintf(path, sizeof(path), "/dev/video%d", i);
			fd = open(path, O_RDWR | O_NONBLOCK);
			if (fd < 0)
				continue;
			if (!xioctl(fd, VIDIOC_QUERYCAP, &cap) && strstr((char *)cap.card, "decoder") &&
			    strstr((char *)cap.driver, "venus")) {
				dev = path;
				close(fd);
				break;
			}
			close(fd);
		}
	}
	if (!dev) { fprintf(stderr, "no Venus decoder\n"); return 1; }
	vfd = open(dev, O_RDWR | O_NONBLOCK);
	CHECK(vfd);
	tfd = open("/dev/qcom_cp_test", O_RDWR);
	CHECK(tfd);
	int plain = getenv("PLAIN") != NULL;
	/* NORMALCAP=1: a secure session given readable frame buffers (must fail) */
	hfd = open(plain || getenv("NORMALCAP") ? "/dev/dma_heap/system" : "/dev/dma_heap/qcom,cp-pixel", O_RDONLY);
	CHECK(hfd);
	printf("decoder %s\n", dev);

	struct v4l2_control c = { .id = CID_SECURE, .value = 1 };
	if (!plain) {
		CHECK(xioctl(vfd, VIDIOC_S_CTRL, &c));
		printf("secure session on\n");
	} else {
		printf("PLAIN: normal session, normal memory\n");
	}

	struct v4l2_format f = { .type = V4L2_BUF_TYPE_VIDEO_OUTPUT_MPLANE };
	f.fmt.pix_mp.pixelformat = V4L2_PIX_FMT_H264;
	f.fmt.pix_mp.width = 640;
	f.fmt.pix_mp.height = 360;
	f.fmt.pix_mp.num_planes = 1;
	f.fmt.pix_mp.plane_fmt[0].sizeimage = IN_SIZE;
	CHECK(xioctl(vfd, VIDIOC_S_FMT, &f));
	struct v4l2_event_subscription sub = { .type = V4L2_EVENT_SOURCE_CHANGE };
	CHECK(xioctl(vfd, VIDIOC_SUBSCRIBE_EVENT, &sub));
	sub.type = V4L2_EVENT_EOS;
	xioctl(vfd, VIDIOC_SUBSCRIBE_EVENT, &sub);

	/* input: one protected buffer per access unit, filled before protecting */
	int nin = nau;
	struct v4l2_requestbuffers rb = { .count = nin, .type = V4L2_BUF_TYPE_VIDEO_OUTPUT_MPLANE,
					  .memory = V4L2_MEMORY_DMABUF };
	CHECK(xioctl(vfd, VIDIOC_REQBUFS, &rb));
	if ((int)rb.count < nin)
		nin = rb.count;
	int *infd = calloc(nau, sizeof(int));
	for (i = 0; i < nau; i++) {
		struct cp_alloc a = { .vmid = 9, .len = IN_SIZE };
		struct cp_fill fl;
		if (plain) {
			struct heap_alloc ha = { .len = IN_SIZE, .fd_flags = O_RDWR | O_CLOEXEC };
			CHECK(xioctl(hfd, HEAP_ALLOC, &ha));
			unsigned char *m = mmap(NULL, IN_SIZE, PROT_WRITE, MAP_SHARED, ha.fd, 0);
			if (m == MAP_FAILED) { perror("mmap"); return 1; }
			memcpy(m, aus[i], aul[i]);
			munmap(m, IN_SIZE);
			infd[i] = ha.fd;
			continue;
		}
		CHECK(xioctl(tfd, CP_ALLOC, &a));
		fl = (struct cp_fill){ .fd = a.fd, .data = (uintptr_t)aus[i], .len = aul[i] };
		CHECK(xioctl(tfd, CP_FILL, &fl));
		infd[i] = a.fd;
	}
	printf("%d protected input buffers (bitstream, filled before protecting)\n", nau);

	int type = V4L2_BUF_TYPE_VIDEO_OUTPUT_MPLANE;
	CHECK(xioctl(vfd, VIDIOC_STREAMON, &type));
	int next = 0, inq = 0;
	for (; next < nin && next < 4; next++, inq++)
		qin(next, infd[next], aul[next], csd[next]);

	/* wait for the source change, then the protected frame buffers */
	struct pollfd pf = { .fd = vfd, .events = POLLPRI | POLLIN | POLLOUT };
	int got_src = 0;
	for (int t = 0; t < 200 && !got_src; t++) {
		poll(&pf, 1, 50);
		struct v4l2_event ev;
		while (!xioctl(vfd, VIDIOC_DQEVENT, &ev))
			if (ev.type == V4L2_EVENT_SOURCE_CHANGE)
				got_src = 1;
		unsigned int idx;
		while (!dq_buf(V4L2_BUF_TYPE_VIDEO_OUTPUT_MPLANE, &idx, NULL)) {
			inq--;
			if (next < nau) {
				qin(idx, infd[next], aul[next], csd[next]);
				next++, inq++;
			}
		}
	}
	if (!got_src) { fprintf(stderr, "no source change event\n"); return 1; }
	struct v4l2_format cf = { .type = V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE };
	CHECK(xioctl(vfd, VIDIOC_G_FMT, &cf));
	unsigned int w = cf.fmt.pix_mp.width, h = cf.fmt.pix_mp.height;
	unsigned int bpl = cf.fmt.pix_mp.plane_fmt[0].bytesperline, csz = cf.fmt.pix_mp.plane_fmt[0].sizeimage;
	printf("capture %ux%u %.4s, bytesperline %u, sizeimage %u\n", w, h,
	       (char *)&cf.fmt.pix_mp.pixelformat, bpl, csz);
	int ncap = nframes + 4;
	struct v4l2_requestbuffers crb = { .count = ncap, .type = V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE,
					   .memory = V4L2_MEMORY_DMABUF };
	CHECK(xioctl(vfd, VIDIOC_REQBUFS, &crb));
	ncap = crb.count;
	int *capfd = calloc(ncap, sizeof(int));
	for (i = 0; i < ncap; i++) {
		struct heap_alloc a = { .len = csz, .fd_flags = O_RDWR | O_CLOEXEC };
		CHECK(xioctl(hfd, HEAP_ALLOC, &a));
		capfd[i] = a.fd;
		q_buf(V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE, i, capfd[i], 0, csz);
	}
	type = V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE;
	CHECK(xioctl(vfd, VIDIOC_STREAMON, &type));
	printf("%d protected frame buffers (pixel)\n", ncap);

	/* decode: the rest of the input, then stop */
	int order[512], nout = 0, nerr = 0, stopped = 0, last = 0;
	for (int t = 0; t < 2000 && !last; t++) {
		poll(&pf, 1, 20);
		unsigned int idx, fl;
		struct v4l2_event ev;
		while (!xioctl(vfd, VIDIOC_DQEVENT, &ev))
			;
		while (!dq_buf(V4L2_BUF_TYPE_VIDEO_OUTPUT_MPLANE, &idx, NULL)) {
			inq--;
			if (next < nau) {
				qin(idx, infd[next], aul[next], csd[next]);
				next++, inq++;
			}
		}
		if (next >= nau && !stopped) {
			struct v4l2_decoder_cmd dc = { .cmd = V4L2_DEC_CMD_STOP };
			CHECK(xioctl(vfd, VIDIOC_DECODER_CMD, &dc));
			stopped = 1;
		}
		while (!dq_buf(V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE, &idx, &fl)) {
			if (fl & V4L2_BUF_FLAG_ERROR)
				nerr++;
			else if (nout < 512)
				order[nout++] = idx;
			if (fl & V4L2_BUF_FLAG_LAST)
				last = 1;
			/* TrustZone zeroes protected memory given back: frames can't be read, reuse them */
			else if (getenv("REQUEUE"))
				q_buf(V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE, idx, capfd[idx], 0, csz);
		}
	}
	printf("decoded: %d frames, %d with errors%s\n", nout, nerr, last ? " (last flag seen)" : " (NO last flag)");
	if (getenv("REQUEUE"))
		return 0;
	type = V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE;
	xioctl(vfd, VIDIOC_STREAMOFF, &type);
	type = V4L2_BUF_TYPE_VIDEO_OUTPUT_MPLANE;
	xioctl(vfd, VIDIOC_STREAMOFF, &type);

	/* reveal the frames, visible NV12 in display order (empty last frames skipped) */
	ofd = open(argv[3], O_WRONLY | O_CREAT | O_TRUNC, 0644);
	CHECK(ofd);
	unsigned int ysl = (h + 31) & ~31u, written = 0;
	for (i = 0; i < nout && (int)written < nframes; i++) {
		int fd = capfd[order[i]];
		CHECK(xioctl(tfd, CP_REVEAL, &fd));
		unsigned char *m = mmap(NULL, csz, PROT_READ, MAP_SHARED, fd, 0);
		if (m == MAP_FAILED) { perror("mmap"); return 1; }
		for (unsigned int y = 0; y < h; y++)
			CHECK(write(ofd, m + y * bpl, w));
		for (unsigned int y = 0; y < h / 2; y++)
			CHECK(write(ofd, m + ysl * bpl + y * bpl, w));
		munmap(m, csz);
		written++;
	}
	close(ofd);
	printf("revealed and written: %u frames to %s\n", written, argv[3]);
	return 0;
}
