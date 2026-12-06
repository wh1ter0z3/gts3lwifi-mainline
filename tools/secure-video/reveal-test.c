/* fill -> protect -> reveal -> read: the readback path of secdec-test */
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <unistd.h>
struct cp_alloc { uint32_t vmid; int32_t fd; uint64_t len; };
struct cp_fill { int32_t fd; uint32_t pad; uint64_t data; uint64_t len; };
#define CP_ALLOC _IOWR('Q', 0x40, struct cp_alloc)
#define CP_FILL _IOW('Q', 0x41, struct cp_fill)
#define CP_REVEAL _IOW('Q', 0x42, int32_t)
int main(int argc, char **argv)
{
	unsigned int vmid = argc > 1 ? atoi(argv[1]) : 10;
	size_t len = 1 << 20;
	int t = open("/dev/qcom_cp_test", O_RDWR);
	unsigned char *src = malloc(len);
	for (size_t i = 0; i < len; i++) src[i] = (i * 7 + 3) & 0xff;
	struct cp_alloc a = { .vmid = vmid, .len = len };
	if (ioctl(t, CP_ALLOC, &a)) { perror("alloc"); return 1; }
	struct cp_fill f = { .fd = a.fd, .data = (uintptr_t)src, .len = len };
	if (ioctl(t, CP_FILL, &f)) { perror("fill"); return 1; }
	int fd = a.fd;
	if (ioctl(t, CP_REVEAL, &fd)) { perror("reveal"); return 1; }
	unsigned char *m = mmap(NULL, len, PROT_READ, MAP_SHARED, a.fd, 0);
	if (m == MAP_FAILED) { perror("mmap"); return 1; }
	size_t bad = 0, zero = 0;
	for (size_t i = 0; i < len; i++) { bad += m[i] != src[i]; zero += !m[i]; }
	printf("vmid %u: %zu of %zu bytes differ, %zu zero\n", vmid, bad, len, zero);
	return 0;
}
