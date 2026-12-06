/*
 * Gate 4: scanout of a protected (content-protection heap) NV12 frame by
 * the msm8996 display controller, through its secure bank. Puts the frame
 * on a free overlay plane of the active CRTC for a few seconds (legacy
 * SetPlane, as root with no compositor running).
 *   secscan-test <heap> [seconds]   heap: qcom,cp-pixel or system (control)
 * With the protected heap and a wrong path the SoC resets.
 */
#include <errno.h>
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <unistd.h>
#include <drm/drm.h>
#include <drm/drm_mode.h>
#include <drm/drm_fourcc.h>
#include <linux/dma-heap.h>

#define W 640
#define H 384
#define CHECK(x) do { if ((x) < 0) { fprintf(stderr, "%s:%d %s: %s\n", __FILE__, __LINE__, #x, strerror(errno)); exit(1); } } while (0)

static int fd;
static int io(unsigned long req, void *arg)
{
	int r;
	do r = ioctl(fd, req, arg); while (r < 0 && (errno == EINTR || errno == EAGAIN));
	return r;
}

int main(int argc, char **argv)
{
	const char *heap = argc > 1 ? argv[1] : "qcom,cp-pixel";
	int secs = argc > 2 ? atoi(argv[2]) : 5;
	setvbuf(stdout, NULL, _IONBF, 0);

	fd = open("/dev/dri/card0", O_RDWR | O_CLOEXEC);
	CHECK(fd);
	struct drm_set_client_cap cap = { DRM_CLIENT_CAP_UNIVERSAL_PLANES, 1 };
	CHECK(io(DRM_IOCTL_SET_CLIENT_CAP, &cap));
	CHECK(io(DRM_IOCTL_SET_MASTER, NULL));

	/* the active CRTC */
	uint32_t crtcs[8] = {0};
	struct drm_mode_card_res res = {0};
	CHECK(io(DRM_IOCTL_MODE_GETRESOURCES, &res));
	res.count_fbs = res.count_connectors = res.count_encoders = 0;
	if (res.count_crtcs > 8) res.count_crtcs = 8;
	res.crtc_id_ptr = (uintptr_t)crtcs;
	CHECK(io(DRM_IOCTL_MODE_GETRESOURCES, &res));
	int ci = -1;
	struct drm_mode_crtc crtc;
	for (unsigned i = 0; i < res.count_crtcs; i++) {
		memset(&crtc, 0, sizeof(crtc));
		crtc.crtc_id = crtcs[i];
		CHECK(io(DRM_IOCTL_MODE_GETCRTC, &crtc));
		if (crtc.mode_valid) { ci = i; break; }
	}
	if (ci < 0) { fprintf(stderr, "no active CRTC\n"); return 1; }
	printf("CRTC %u (index %d): %ux%u\n", crtc.crtc_id, ci, crtc.mode.hdisplay, crtc.mode.vdisplay);

	/* a free plane of it that takes NV12 */
	uint32_t planes[32];
	struct drm_mode_get_plane_res pr = { .plane_id_ptr = (uintptr_t)planes, .count_planes = 32 };
	CHECK(io(DRM_IOCTL_MODE_GETPLANERESOURCES, &pr));
	uint32_t plane_id = 0;
	for (unsigned i = 0; i < pr.count_planes && !plane_id; i++) {
		uint32_t fmts[64];
		struct drm_mode_get_plane p = { .plane_id = planes[i], .format_type_ptr = (uintptr_t)fmts, .count_format_types = 64 };
		CHECK(io(DRM_IOCTL_MODE_GETPLANE, &p));
		if (!(p.possible_crtcs & (1u << ci)) || p.fb_id || p.crtc_id)
			continue;
		for (unsigned f = 0; f < p.count_format_types && f < 64; f++)
			if (fmts[f] == DRM_FORMAT_NV12) { plane_id = planes[i]; break; }
	}
	if (!plane_id) { fprintf(stderr, "no free NV12 plane\n"); return 1; }
	printf("plane %u\n", plane_id);

	/* the frame */
	char path[64];
	snprintf(path, sizeof(path), "/dev/dma_heap/%s", heap);
	int hfd = open(path, O_RDONLY | O_CLOEXEC);
	CHECK(hfd);
	struct dma_heap_allocation_data a = { .len = W * H * 3 / 2, .fd_flags = O_RDWR | O_CLOEXEC };
	CHECK(ioctl(hfd, DMA_HEAP_IOCTL_ALLOC, &a));
	struct drm_prime_handle ph = { .fd = a.fd };
	CHECK(io(DRM_IOCTL_PRIME_FD_TO_HANDLE, &ph));
	struct drm_mode_fb_cmd2 fb = { .width = W, .height = H, .pixel_format = DRM_FORMAT_NV12 };
	fb.handles[0] = fb.handles[1] = ph.handle;
	fb.pitches[0] = fb.pitches[1] = W;
	fb.offsets[1] = W * H;
	CHECK(io(DRM_IOCTL_MODE_ADDFB2, &fb));
	printf("%s frame: fb %u\n", heap, fb.fb_id);

	struct drm_mode_set_plane sp = { .plane_id = plane_id, .crtc_id = crtc.crtc_id, .fb_id = fb.fb_id,
		.crtc_w = W, .crtc_h = H, .src_w = W << 16, .src_h = H << 16 };
	if (io(DRM_IOCTL_MODE_SETPLANE, &sp) < 0) {
		printf("SetPlane refused: %s\n", strerror(errno));
	} else {
		printf("on the plane, scanning out for %d s\n", secs);
		sleep(secs);
		sp.fb_id = 0;
		sp.crtc_id = 0;
		CHECK(io(DRM_IOCTL_MODE_SETPLANE, &sp));
		printf("off the plane\n");
	}
	CHECK(io(DRM_IOCTL_MODE_RMFB, &fb.fb_id));
	printf("done\n");
	return 0;
}
