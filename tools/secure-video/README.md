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

IOMMU budget: Venus SMMU (d40000) has 42 stream-match registers and 7
context banks (non-secure 20 SIDs; stock's secure banks 9 + 4 + 9 SIDs:
42), the display's (d00000) 2 and 2 (non-secure and secure bank).

Next: Venus secure sessions (its secure context banks with page tables
shared with the CP VMIDs, the `cp_*` layout in `msm8996_res`, secure
buffers mapped by type), then the display. qseecom's modfd path (patch 0243)
maps the buffer through the heap's map_dma_buf (no cache maintenance: fine)
but takes one contiguous piece only, and the 32-bit Widevine stack's
command carries 32-bit addresses: the bitstream heap needs contiguous
buffers below 4 GiB (GFP_DMA32, up to 4 MiB from the page allocator, CMA
beyond). The probe's 64 KiB came from 0x10fff0000.
