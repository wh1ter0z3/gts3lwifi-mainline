// SPDX-License-Identifier: BSD-3-Clause
/*
 * Open replacement for Qualcomm's libcpion (content-protection ION helpers
 * used by liboemcrypto) on a kernel without ION: buffers come from the
 * DMA-BUF heap of the qseecom memory region (physically contiguous, which
 * TrustZone apps need), falling back to the CMA heap.
 * cp_ion_alloc's out[0] is the ION "handle" (here a second fd of the
 * dma-buf), out[1] the shareable fd.
 */
#include <errno.h>
#include <fcntl.h>
#include <stdint.h>
#include <string.h>
#include <unistd.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <linux/dma-heap.h>
#include <android/log.h>

#define LOG(...) __android_log_print(ANDROID_LOG_INFO, "cpion-open", __VA_ARGS__)

static const char *heaps[] = { "/dev/dma_heap/qseecom@fd400000",
			       "/dev/dma_heap/default_cma_region", NULL };

int cp_ion_open(void)
{
	int i, fd;

	for (i = 0; heaps[i]; i++) {
		fd = open(heaps[i], O_RDONLY | O_CLOEXEC);
		if (fd >= 0) {
			LOG("open %s: fd %d", heaps[i], fd);
			return fd;
		}
	}
	LOG("no DMA-BUF heap: %s", strerror(errno));
	return -1;
}

int cp_ion_alloc(int heap_fd, size_t len, size_t align, unsigned int heap_mask,
		 unsigned int flags, int *out)
{
	struct dma_heap_allocation_data d = {
		.len = len, .fd_flags = O_RDWR | O_CLOEXEC,
	};

	if (heap_fd < 0 || !out)
		return -1;
	if (ioctl(heap_fd, DMA_HEAP_IOCTL_ALLOC, &d) < 0) {
		LOG("alloc %zu (align %zu, heaps %#x, flags %#x): %s", len,
		    align, heap_mask, flags, strerror(errno));
		return -1;
	}
	/* ION had a handle and a separate shared fd: callers close both */
	out[0] = dup(d.fd);
	out[1] = d.fd;
	LOG("alloc %zu (heaps %#x, flags %#x): fd %u", len, heap_mask, flags,
	    d.fd);
	return 0;
}

int cp_mmap(void **vaddr, size_t len, int fd)
{
	void *p;

	if (!vaddr || fd < 0)
		return -1;
	p = mmap(NULL, len, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
	if (p == MAP_FAILED) {
		LOG("mmap fd %d len %zu: %s", fd, len, strerror(errno));
		*vaddr = NULL;
		return -1;
	}
	*vaddr = p;
	return 0;
}

int cp_unmap(void *vaddr, size_t len)
{
	return vaddr ? munmap(vaddr, len) : -1;
}

/* d is cp_ion_alloc's out: { handle, fd } */
int cp_ion_free(int heap_fd, int *d)
{
	if (heap_fd < 0 || !d)
		return -1;
	if (d[1] > 0)
		close(d[1]);
	if (d[0] > 0)
		close(d[0]);
	d[0] = d[1] = -1;
	return 0;
}

int cp_ion_close(int heap_fd)
{
	return heap_fd >= 0 ? close(heap_fd) : -1;
}
