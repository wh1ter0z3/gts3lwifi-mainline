// SPDX-License-Identifier: GPL-2.0
/*
 * ksu-load: load KernelSU's kernelsu.ko on a kernel that doesn't export the
 * symbols it uses, the way KernelSU's own ksuinit does: every undefined
 * symbol of the module is looked up in /proc/kallsyms (kernel symbols only,
 * first match wins, ".llvm." and "$" suffixes dropped) and turned into an
 * absolute one, then the module goes to init_module(). Static, for gsi-init.
 *
 * KernelSU sets itself up for a boot only when PID 1 loads it (else it takes
 * itself for loaded into a running system), so gsi-init execs this as its
 * last step and it execs the given program (switch_root) after the load,
 * whatever the outcome: a module that fails must not stop the boot.
 *
 * A module only fits the exact kernel build it was compiled against (every
 * 7.3.1 build has the same vermagic), so <kernelsu.ko>.kver must hold that
 * kernel's version string (uname -v): without it, or for another build,
 * the module isn't loaded.
 *
 * usage: ksu-load [-p <proc dir>] <kernelsu.ko> [-- <program> [args...]]
 */
#include <elf.h>
#include <errno.h>
#include <fcntl.h>
#include <stdint.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/syscall.h>
#include <unistd.h>

static char *slurp(const char *path, size_t *len)
{
	/* to the end of the file: /proc's files report a size of 0 */
	int fd = open(path, O_RDONLY | O_CLOEXEC);
	size_t cap = 4096, got = 0;
	char *buf;
	ssize_t n;

	if (fd < 0)
		return NULL;
	buf = malloc(cap);
	while (buf && (n = read(fd, buf + got, cap - got)) > 0) {
		got += n;
		if (got == cap)
			buf = realloc(buf, cap *= 2);
	}
	close(fd);
	*len = got;
	return buf;
}

static void say(const char *fmt, ...)
{
	char msg[256];
	int n = snprintf(msg, sizeof(msg), "<4>ksu-load: "), fd;
	va_list ap;

	va_start(ap, fmt);
	vsnprintf(msg + n, sizeof(msg) - n, fmt, ap);
	va_end(ap);
	fprintf(stderr, "%s\n", msg + 3);
	fd = open("/dev/kmsg", O_WRONLY | O_CLOEXEC);
	if (fd >= 0) {
		if (write(fd, msg, strlen(msg)) < 0) {
			/* no kernel log: stderr has it */
		}
		close(fd);
	}
}

struct undef {
	const char *name;
	Elf64_Sym *sym;
};

static int cmp_undef(const void *a, const void *b)
{
	return strcmp(((const struct undef *)a)->name, ((const struct undef *)b)->name);
}

static int same_kernel(const char *proc, const char *path)
{
	char a[256] = "", b[256] = "", p[512];
	size_t len;
	char *s;

	snprintf(p, sizeof(p), "%s.kver", path);
	if (!(s = slurp(p, &len)))
		return say("no %s: not loading", p), 0;
	snprintf(a, sizeof(a), "%.*s", (int)len, s);
	snprintf(p, sizeof(p), "%s/sys/kernel/version", proc);
	if (!(s = slurp(p, &len)))
		return say("can't read %s", p), 0;
	snprintf(b, sizeof(b), "%.*s", (int)len, s);
	a[strcspn(a, "\n")] = 0;
	b[strcspn(b, "\n")] = 0;
	if (strcmp(a, b))
		return say("module built for \"%s\", kernel is \"%s\": not loading", a, b), 0;
	return 1;
}

static int load(const char *proc, const char *path)
{
	size_t len, nund = 0, left;
	char *mod, kptr[16] = "", line[512];
	Elf64_Ehdr *eh;
	Elf64_Shdr *sh;
	Elf64_Sym *syms = NULL;
	const char *strtab = NULL;
	size_t nsyms = 0, i;
	struct undef *und;
	FILE *ks;
	int fd;

	char kpath[256], kspath[256];

	if (!same_kernel(proc, path))
		return 1;
	mod = slurp(path, &len);
	if (!mod) {
		say("can't read %s: %s", path, strerror(errno));
		return 1;
	}
	if (len < sizeof(*eh)) {
		say("%s: not a module", path);
		return 1;
	}
	eh = (Elf64_Ehdr *)mod;
	if (memcmp(eh->e_ident, ELFMAG, SELFMAG) || eh->e_ident[EI_CLASS] != ELFCLASS64 ||
	    eh->e_shoff + (size_t)eh->e_shnum * sizeof(*sh) > len) {
		say("%s: not a 64-bit ELF module", path);
		return 1;
	}
	sh = (Elf64_Shdr *)(mod + eh->e_shoff);
	for (i = 0; i < eh->e_shnum; i++) {
		if (sh[i].sh_type != SHT_SYMTAB || sh[i].sh_link >= eh->e_shnum)
			continue;
		syms = (Elf64_Sym *)(mod + sh[i].sh_offset);
		nsyms = sh[i].sh_size / sizeof(Elf64_Sym);
		strtab = mod + sh[sh[i].sh_link].sh_offset;
	}
	if (!syms) {
		say("%s: no symbol table", path);
		return 1;
	}

	und = calloc(nsyms, sizeof(*und));
	for (i = 1; i < nsyms; i++)
		if (syms[i].st_shndx == SHN_UNDEF && strtab[syms[i].st_name]) {
			und[nund].name = strtab + syms[i].st_name;
			und[nund++].sym = &syms[i];
		}
	qsort(und, nund, sizeof(*und), cmp_undef);
	left = nund;

	/* root sees real addresses with kptr_restrict 0 or 1, not 2 */
	snprintf(kpath, sizeof(kpath), "%s/sys/kernel/kptr_restrict", proc);
	snprintf(kspath, sizeof(kspath), "%s/kallsyms", proc);
	fd = open(kpath, O_RDWR | O_CLOEXEC);
	if (fd >= 0) {
		ssize_t n = read(fd, kptr, sizeof(kptr) - 1);

		kptr[n > 0 ? n : 0] = 0;
		lseek(fd, 0, SEEK_SET);
		if (write(fd, "1", 1) < 0)
			say("can't set kptr_restrict: %s", strerror(errno));
	}
	ks = fopen(kspath, "re");
	while (ks && left && fgets(line, sizeof(line), ks)) {
		char *addr = strtok(line, " \t\n"), *type = strtok(NULL, " \t\n");
		char *name = strtok(NULL, " \t\n"), *cut;
		struct undef key, *u;

		if (!addr || !type || !name)
			continue;
		if (strtok(NULL, " \t\n"))	/* "[module]": past the kernel's own */
			break;
		if ((cut = strchr(name, '$')) || (cut = strstr(name, ".llvm.")))
			*cut = 0;
		key.name = name;
		u = bsearch(&key, und, nund, sizeof(*und), cmp_undef);
		if (!u || u->sym->st_shndx != SHN_UNDEF)
			continue;
		u->sym->st_shndx = SHN_ABS;
		u->sym->st_value = strtoull(addr, NULL, 16);
		left--;
	}
	if (ks)
		fclose(ks);
	if (fd >= 0) {
		lseek(fd, 0, SEEK_SET);
		if (write(fd, kptr, strlen(kptr)) < 0)
			say("can't restore kptr_restrict: %s", strerror(errno));
		close(fd);
	}
	for (i = 0; i < nund; i++)
		if (und[i].sym->st_shndx == SHN_UNDEF)
			say("not in kallsyms: %s", und[i].name);

	if (syscall(SYS_init_module, mod, len, "") < 0) {
		say("init_module: %s", strerror(errno));
		return errno == EEXIST ? 0 : 1;
	}
	say("KernelSU loaded (pid %d)", (int)getpid());
	return 0;
}

int main(int argc, char **argv)
{
	const char *proc = "/proc";
	int i = 1;

	if (i + 1 < argc && !strcmp(argv[i], "-p")) {
		proc = argv[i + 1];
		i += 2;
	}
	if (i >= argc) {
		fprintf(stderr, "usage: %s [-p <proc dir>] <kernelsu.ko> [-- <program> [args...]]\n", argv[0]);
		return 2;
	}
	int ret = load(proc, argv[i]);

	if (i + 2 < argc && !strcmp(argv[i + 1], "--")) {
		execv(argv[i + 2], argv + i + 2);
		say("exec %s: %s", argv[i + 2], strerror(errno));
		return 127;
	}
	return ret;
}
