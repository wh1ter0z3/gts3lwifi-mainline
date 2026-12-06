# Secure video (Widevine HD): prototypes

Work in progress for content whose licence demands the secure video path
(docs/widevine.md). The plan: content-protected memory (hyp_assign to the
CP VMIDs), the Widevine TrustZone app decrypting into it, Venus decoding
in secure context banks, the display scanning out from its secure bank.

Built out of tree against the kernel package's own tree
(`make -C <tree> ARCH=arm64 LLVM=1 M=<dir> KBUILD_MODPOST_WARN=1 modules`).

| File | What | Result on the SM-T820 (linux r33) |
|---|---|---|
| `scmprobe.c` | hyp_assign of 64 KiB from HLOS to CP_BITSTREAM, CP_PIXEL, CP_NON_PIXEL and back | all accepted (0), stable |
| `scmprobe2.c` | TZBSP_MEM_PROTECT_VIDEO_VAR with stock's values (0, 0x70800000, 0x1000000, 0x24800000) | -22 with Venus stopped; with Venus running the SoC resets. Its place is right after the firmware starts: `msm8996_res` with these `cp_*` values (mainline's venus_boot then makes the call) boots, and decoding stays bit-exact (90/90 frames against software) |
| `wvsecure/` | gate 2: Samsung's Widevine HAL (HIDL) directly, licence through Google's test proxy, the first encrypted sample of the "Tears of Steel" SD test stream decrypted with a secure destination (a native handle around a dma-buf: fd, offset 0, size). Built in the AOSP tree (`m wvsecure`), run on a permissive build with `qcom_cp_heap.ko` loaded by the `gts3-dbg.rc` root helper | decrypt into a `qcom,cp-bitstream` buffer: status 0, all 43905 bytes; the same into normal memory (qseecom heap) as the secure destination: status 12, 0 bytes. The TrustZone app checks that the destination is protected, and the heap's memory passes |
| `qcom_cp_heap.c` | dma-buf heaps `qcom,cp-bitstream`, `qcom,cp-pixel`, `qcom,cp-non-pixel`: zeroed chunks, written back from the caches, assigned to the VMID; no CPU mapping; devices map without cache maintenance; back to HLOS, zeroed and freed on release (leaked if TrustZone keeps them) | `cpheap-test.c`: 50 rounds x 3 heaps x 64 KiB, 1 MiB, 12 MiB: no failures, mmap refused, no memory lost |
| `kernel/` | gate 3, against linux 7.3.1 (r33): arm-smmu-qcom secure context banks (page-table pages shared with the VMID, from a pool that a work item refills: the DMA API maps with GFP_ATOMIC), the heaps built in (`CONFIG_DMABUF_HEAPS_QCOM_CP=y`, plus `qcom_cp_heap_alloc()` and `qcom_cp_heap_vmid()`), the gts3lwifi DT banks, Venus secure sessions (control "Secure Session", buffers by type in the secure banks, protected EOS buffer, RESTORE_THRESHOLD, `cp_*` layout) | see `secdec-test.c` |
| `secdec-test.c` | gate 3: the 40 access units of a 640x360 H.264 clip, each in a protected bitstream buffer (filled through the heap's test device, `qcom_cp_heap.test=1`), decoded by Venus in a secure session into `qcom,cp-pixel` frame buffers. `PLAIN=1`: the same in a normal session from normal memory; `NORMALCAP=1`: a secure session given normal frame buffers; `REQUEUE=1`: frame buffers reused | secure: 40 frames + the empty last buffer, no errors, last flag, no session error; same as PLAIN. NORMALCAP: refused at QBUF (without the check: the SoC resets as soon as Venus writes). Normal decoding on that kernel stays bit-exact (90/90 frames) |
| `reveal-test.c`, `scmprobe3.c` | can a protected buffer be read after decoding? | no: TrustZone zeroes a page that goes from a CP VMID back to HLOS (4080 of 4096 pattern bytes gone, the 16 left are the pattern's zeros), and refuses (-22) both {CP_PIXEL RW, HLOS R} and {HLOS RW, CP_PIXEL RW}. Decoded pictures can only be checked on a screen (gate 4). Never do cache maintenance on a protected page: that resets the SoC too |

IOMMU budget: Venus SMMU (d40000) has 42 stream-match registers and 7
context banks (non-secure 20 SIDs; stock's secure banks 9 + 4 + 9 SIDs:
42), the display's (d00000) 2 and 2 (non-secure and secure bank).

Gate 3 passed (2026-12-06). Gate 5 (Android) works on the decode side
(2026-12-06): Widevine L1 content that demands a secure decoder
(HW_SECURE_DECODE, HW_SECURE_ALL) plays on `c2.v4l2.avc.decoder.secure` with
LineageOS 24, 24 fps, nothing dropped; the Android side is in the device tree
(branch secure-video). Kernel patches 0005 and 0006 keep protected memory
away from the GPU, the display and swiotlb bounce buffers (each a SoC reset).
Venus only starts a session from parameter sets inside the picture's buffer
(`secdec-test` `CSDSPLIT=1`, flagged buffers of their own, fails in normal
sessions too), so the DRM HAL puts them there for secure ones. Tearing down a
secure session that never started (input still queued) reset the SoC three
times: to look at. Next: gate 4, the display scanning out
protected frames (the MDP's secure bank, VMID CP_PIXEL, secure pipes):
needs a screen. Then the Android side (secure codec names, protected
buffers in gralloc and the composer).

qseecom's modfd path (patch 0243) maps the buffer through the heap's
map_dma_buf (no cache maintenance: fine) but takes one contiguous piece
only, and the 32-bit Widevine stack's command carries 32-bit addresses:
the bitstream heap's user buffers are contiguous below 4 GiB (GFP_DMA32,
up to 4 MiB). The probe's 64 KiB came from 0x10fff0000.
