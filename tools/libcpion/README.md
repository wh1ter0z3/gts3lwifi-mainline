# Open libcpion

Qualcomm's `libcpion.so` (content-protection ION helpers, used by Widevine's
`liboemcrypto`) for a kernel without ION: buffers come from the DMA-BUF heap
of the qseecom memory region (physically contiguous, as TrustZone apps need),
falling back to the CMA heap. Drop-in: the same six functions
(`cp_ion_open`, `cp_ion_alloc`, `cp_mmap`, `cp_unmap`, `cp_ion_free`,
`cp_ion_close`), worked out from the stock library.

With it, the stock 32-bit Widevine HAL (drm@1.1) reached L1 on mainline: see
[docs/widevine.md](../../docs/widevine.md). Build it for Android (32-bit, as
the Widevine HAL):

    armv7a-linux-androideabi28-clang -O2 -fPIC -shared \
        -Wl,-soname,libcpion.so -o libcpion.so cpion.c -llog
