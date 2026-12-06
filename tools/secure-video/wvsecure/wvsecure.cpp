// SPDX-License-Identifier: Apache-2.0
//
// Secure video, gate 2: does the tablet's Widevine TrustZone app decrypt
// into content-protected memory? Samsung's Widevine HAL (HIDL) directly:
// provisioning and a licence (relayed through files in <dir>, as wvplay),
// the first encrypted sample of <file.mp4>, then ICryptoPlugin::decrypt
// into normal memory (control) and with a secure destination: a native
// handle around a qcom,cp-bitstream dma-buf (CPU can't read it back).
//   wvsecure <dir> <file.mp4> [ints in the secure handle: none|offset|offset,size] [heap]
// heap: the secure destination's dma-buf heap (default qcom,cp-bitstream;
// a normal one, e.g. qseecom@fd400000, as a counter-test)
// A test tool, never part of an image.
#include <android/hardware/drm/1.0/ICryptoFactory.h>
#include <android/hardware/drm/1.0/ICryptoPlugin.h>
#include <android/hardware/drm/1.0/IDrmPlugin.h>
#include <android/hardware/drm/1.1/IDrmFactory.h>
#include <cutils/native_handle.h>
#include <fcntl.h>
#include <hidl/HidlSupport.h>
#include <media/NdkMediaExtractor.h>
#include <stdio.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>
#include <string>
#include <vector>

using namespace android::hardware::drm::V1_0;
using android::sp;
using android::hardware::hidl_array;
using android::hardware::hidl_handle;
using android::hardware::hidl_memory;
using android::hardware::hidl_string;
using android::hardware::hidl_vec;
namespace V1_1 = android::hardware::drm::V1_1;

struct heap_alloc { uint64_t len; uint32_t fd; uint32_t fd_flags; uint64_t heap_flags; };
#define HEAP_ALLOC _IOWR('H', 0x0, struct heap_alloc)

static const uint8_t WV[16] = {0xed, 0xef, 0x8b, 0xa9, 0x79, 0xd6, 0x4a, 0xce,
                               0xa3, 0xc8, 0x27, 0xdc, 0xd5, 0x1d, 0x21, 0xed};
static std::string dir;

static void put(const char* n, const void* p, size_t len) {
    std::string t = dir + "/" + n + ".tmp", f = dir + "/" + n;
    FILE* o = fopen(t.c_str(), "wb");
    if (!o) return;
    fwrite(p, 1, len, o);
    fclose(o);
    rename(t.c_str(), f.c_str());
}

static std::vector<uint8_t> get(const char* n, int wait) {
    std::string f = dir + "/" + n;
    for (int i = 0; i <= wait; i++) {
        FILE* in = fopen(f.c_str(), "rb");
        if (in) {
            std::vector<uint8_t> v;
            uint8_t b[4096];
            size_t k;
            while ((k = fread(b, 1, sizeof(b), in)) > 0) v.insert(v.end(), b, b + k);
            fclose(in);
            return v;
        }
        sleep(1);
    }
    return {};
}

static hidl_memory memfdMemory(const void* data, size_t size, int* fdOut) {
    int fd = memfd_create("wvsecure", MFD_CLOEXEC);
    ftruncate(fd, size);
    if (data) pwrite(fd, data, size, 0);
    native_handle_t* h = native_handle_create(1, 0);
    h->data[0] = fd;
    *fdOut = fd;
    return hidl_memory("ashmem", hidl_handle(h), size);
}

int main(int argc, char** argv) {
    if (argc < 3) {
        printf("usage: wvsecure <dir> <file.mp4> [none|offset|offset,size]\n");
        return 1;
    }
    dir = argv[1];
    std::string ints = argc > 3 ? argv[3] : "offset,size";
    std::string heap = argc > 4 ? argv[4] : "qcom,cp-bitstream";
    hidl_array<uint8_t, 16> uuid(WV);

    sp<V1_1::IDrmFactory> df = V1_1::IDrmFactory::getService("widevine");
    if (!df) { printf("no IDrmFactory widevine\n"); return 1; }
    sp<IDrmPlugin> drm;
    df->createPlugin(uuid, "com.gts3.wvsecure", [&](Status s, const sp<IDrmPlugin>& p) {
        printf("createPlugin %d\n", (int)s);
        drm = p;
    });
    if (!drm) return 1;

    hidl_vec<uint8_t> sid;
    Status st = Status::ERROR_DRM_UNKNOWN;
    auto openSession = [&] {
        drm->openSession([&](Status s, const hidl_vec<uint8_t>& id) { st = s; sid = id; });
        printf("openSession %d\n", (int)st);
    };
    openSession();
    if (st == Status::ERROR_DRM_NOT_PROVISIONED) {
        hidl_vec<uint8_t> req;
        std::string url;
        drm->getProvisionRequest("", "", [&](Status s, const hidl_vec<uint8_t>& r, const hidl_string& u) {
            printf("getProvisionRequest %d, %zu bytes\n", (int)s, r.size());
            req = r;
            url = u;
        });
        unlink((dir + "/prov.resp").c_str());
        put("prov.url", url.data(), url.size());
        put("prov.req", req.data(), req.size());
        std::vector<uint8_t> resp = get("prov.resp", 300);
        drm->provideProvisionResponse(resp, [&](Status s, const hidl_vec<uint8_t>&, const hidl_vec<uint8_t>&) {
            printf("provideProvisionResponse %d\n", (int)s);
        });
        openSession();
    }
    if (st != Status::OK) return 1;

    std::vector<uint8_t> pssh = get("pssh.bin", 0);
    hidl_vec<uint8_t> kreq;
    drm->getKeyRequest(sid, pssh, "video/mp4", KeyType::STREAMING, {},
                       [&](Status s, const hidl_vec<uint8_t>& r, KeyRequestType, const hidl_string&) {
                           printf("getKeyRequest %d, %zu bytes\n", (int)s, r.size());
                           kreq = r;
                       });
    unlink((dir + "/lic.resp").c_str());
    put("lic.req", kreq.data(), kreq.size());
    std::vector<uint8_t> lic = get("lic.resp", 300);
    drm->provideKeyResponse(sid, lic, [&](Status s, const hidl_vec<uint8_t>&) {
        printf("provideKeyResponse %d\n", (int)s);
    });

    // the first encrypted sample of the video track
    int mfd = open(argv[2], O_RDONLY);
    struct stat sb;
    fstat(mfd, &sb);
    AMediaExtractor* ex = AMediaExtractor_new();
    AMediaExtractor_setDataSourceFd(ex, mfd, 0, sb.st_size);
    for (size_t i = 0; i < AMediaExtractor_getTrackCount(ex); i++) {
        AMediaFormat* f = AMediaExtractor_getTrackFormat(ex, i);
        const char* mime = nullptr;
        AMediaFormat_getString(f, AMEDIAFORMAT_KEY_MIME, &mime);
        if (mime && !strncmp(mime, "video/", 6)) { AMediaExtractor_selectTrack(ex, i); break; }
    }
    std::vector<uint8_t> sample(4 << 20);
    hidl_vec<SubSample> subs;
    hidl_array<uint8_t, 16> key, iv;
    size_t size = 0, enc = 0;
    for (int n = 0; n < 2000; n++) {
        ssize_t sz = AMediaExtractor_readSampleData(ex, sample.data(), sample.size());
        if (sz < 0) break;
        AMediaCodecCryptoInfo* ci = AMediaExtractor_getSampleCryptoInfo(ex);
        if (ci) {
            size_t ns = AMediaCodecCryptoInfo_getNumSubSamples(ci);
            std::vector<size_t> clr(ns), en(ns);
            AMediaCodecCryptoInfo_getClearBytes(ci, clr.data());
            AMediaCodecCryptoInfo_getEncryptedBytes(ci, en.data());
            for (size_t k = 0; k < ns; k++) enc += en[k];
            if (enc) {
                subs.resize(ns);
                for (size_t k = 0; k < ns; k++) {
                    subs[k].numBytesOfClearData = clr[k];
                    subs[k].numBytesOfEncryptedData = en[k];
                }
                AMediaCodecCryptoInfo_getKey(ci, key.data());
                AMediaCodecCryptoInfo_getIV(ci, iv.data());
                size = sz;
                printf("encrypted sample %d: %zu bytes, %zu subsamples, %zu encrypted, mode %d\n", n, size, ns,
                       enc, (int)AMediaCodecCryptoInfo_getMode(ci));
                AMediaCodecCryptoInfo_delete(ci);
                break;
            }
            AMediaCodecCryptoInfo_delete(ci);
        }
        AMediaExtractor_advance(ex);
    }
    if (!size) { printf("no encrypted sample\n"); return 1; }

    sp<ICryptoFactory> cf = ICryptoFactory::getService("widevine");
    sp<ICryptoPlugin> crypto;
    cf->createPlugin(uuid, sid, [&](Status s, const sp<ICryptoPlugin>& p) {
        printf("crypto createPlugin %d\n", (int)s);
        crypto = p;
    });
    if (!crypto) return 1;
    printf("requiresSecureDecoderComponent(video/avc): %d\n",
           (bool)crypto->requiresSecureDecoderComponent("video/avc"));

    int srcfd, dstfd;
    crypto->setSharedBufferBase(memfdMemory(sample.data(), size, &srcfd), 0);
    crypto->setSharedBufferBase(memfdMemory(nullptr, size, &dstfd), 1);
    SharedBuffer src{0, 0, size};

    // control: into normal memory
    DestinationBuffer clear;
    clear.type = BufferType::SHARED_MEMORY;
    clear.nonsecureMemory = SharedBuffer{1, 0, size};
    crypto->decrypt(false, key, iv, Mode::AES_CTR, Pattern{0, 0}, subs, src, 0, clear,
                    [&](Status s, uint32_t n, const hidl_string& e) {
                        printf("decrypt to normal memory: %d, %u bytes %s\n", (int)s, n, e.c_str());
                    });

    // the secure destination: a qcom,cp-bitstream buffer
    int hfd = open(("/dev/dma_heap/" + heap).c_str(), O_RDONLY | O_CLOEXEC);
    struct heap_alloc a = {};
    a.len = 1 << 20;
    a.fd_flags = O_RDWR | O_CLOEXEC;
    if (hfd < 0 || ioctl(hfd, HEAP_ALLOC, &a) < 0) {
        printf("%s: %s\n", heap.c_str(), strerror(errno));
        return 1;
    }
    int nints = ints == "none" ? 0 : ints == "offset" ? 1 : 2;
    native_handle_t* sh = native_handle_create(1, nints);
    sh->data[0] = a.fd;
    if (nints > 0) sh->data[1] = 0;
    if (nints > 1) sh->data[2] = (int)a.len;
    DestinationBuffer sec;
    sec.type = BufferType::NATIVE_HANDLE;
    sec.secureMemory = hidl_handle(sh);
    printf("secure destination: fd %u, %d int(s)\n", a.fd, nints);
    crypto->decrypt(true, key, iv, Mode::AES_CTR, Pattern{0, 0}, subs, src, 0, sec,
                    [&](Status s, uint32_t n, const hidl_string& e) {
                        printf("decrypt to %s (secure destination): %d, %u bytes %s\n", heap.c_str(), (int)s, n,
                               e.c_str());
                    });
    return 0;
}
