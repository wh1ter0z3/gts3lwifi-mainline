/* allocate, try to map, free: qcom,cp-* dma-buf heaps */
#include <errno.h>
#include <fcntl.h>
#include <stdint.h>
#include <sys/ioctl.h>
/* <linux/dma-heap.h> */
struct dma_heap_allocation_data { uint64_t len; uint32_t fd; uint32_t fd_flags; uint64_t heap_flags; };
#define DMA_HEAP_IOCTL_ALLOC _IOWR('H', 0x0, struct dma_heap_allocation_data)
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <unistd.h>

static long memfree(void)
{
	char l[128]; long v = -1; FILE *f = fopen("/proc/meminfo", "r");
	while (f && fgets(l, sizeof(l), f))
		if (sscanf(l, "MemFree: %ld", &v) == 1) break;
	if (f) fclose(f);
	return v;
}

int main(int argc, char **argv)
{
	const char *heaps[] = { "qcom,cp-bitstream", "qcom,cp-pixel", "qcom,cp-non-pixel" };
	const size_t sizes[] = { 64 << 10, 1 << 20, 12 << 20 };
	int rounds = argc > 1 ? atoi(argv[1]) : 50, r, h, s, fails = 0;
	long m0 = memfree();

	for (r = 0; r < rounds; r++)
		for (h = 0; h < 3; h++) {
			char p[64]; int hfd;
			snprintf(p, sizeof(p), "/dev/dma_heap/%s", heaps[h]);
			hfd = open(p, O_RDONLY | O_CLOEXEC);
			if (hfd < 0) { perror(p); return 1; }
			for (s = 0; s < 3; s++) {
				struct dma_heap_allocation_data a = { .len = sizes[s], .fd_flags = O_RDWR | O_CLOEXEC };
				void *m;
				if (ioctl(hfd, DMA_HEAP_IOCTL_ALLOC, &a) < 0) {
					fprintf(stderr, "%s %zu: alloc: %s\n", heaps[h], sizes[s], strerror(errno));
					fails++; continue;
				}
				m = mmap(NULL, sizes[s], PROT_READ, MAP_SHARED, a.fd, 0);
				if (m != MAP_FAILED) {
					fprintf(stderr, "%s: mmap ALLOWED (must not be)\n", heaps[h]);
					munmap(m, sizes[s]); fails++;
				} else if (r == 0 && s == 0)
					printf("%s: alloc ok, mmap refused (%s)\n", heaps[h], strerror(errno));
				close(a.fd);
			}
			close(hfd);
		}
	printf("%d rounds x 3 heaps x 3 sizes, %d failures; MemFree %ld -> %ld kB\n", rounds, fails, m0, memfree());
	return fails != 0;
}
