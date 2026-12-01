# Open libQSEEComAPI

Qualcomm's QSEECom client API (the one Android HALs and `qseecomd` link
against: `QSEECom_start_app`, `QSEECom_send_cmd`, listeners, ...) on top of
this repository's `/dev/qseecom` driver (kernel patches 0190, 0192, 0242,
0243): the downstream ioctl ABI, with shared buffers from a DMA-BUF heap
(`/dev/dma_heap/qseecom*`) instead of ION. The handle layout and call order
follow Qualcomm's library, so the stock HALs work unchanged:

- the Galaxy Tab S3's fingerprint HAL, on Android and on Linux through
  libhybris (`pmaports/gts3-fpd`, which builds a copy of this file);
- Widevine L1's `liboemcrypto` (with [libcpion](../libcpion)), keymaster,
  gatekeeper, and `qseecomd`'s listeners.

What it does beyond a plain port:

- 32- and 64-bit clients: every pointer in the ioctl structures is 64-bit;
- command buffers outside the shared buffer (`liboemcrypto` keeps them on its
  stack) are copied through it, since the kernel only passes the shared
  buffer to TrustZone;
- `QSEECom_send_modified_cmd(_64)`: buffer fds whose physical addresses the
  kernel writes into the command (`SEND_MODFD_CMD`, patch 0243).

Build: `make` (Linux), `make bionic` (Android libraries under libhybris,
without the NDK), or with the NDK (see the Makefile). Another kernel interface
than this driver's (e.g. a different relay) needs its ioctls mapped.
