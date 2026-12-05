# Widevine DRM

## Status (2026-12-05)

| Level | Where | State |
|---|---|---|
| L1 (hardware) | Android from the zips (test 5 on), the tablet's own TrustZone app | works: provisioned, L1 licences, Google's test streams decrypted and decoded on the hardware decoder; content whose licence demands the secure video path (most streaming services' HD) fails after its clear intro: mainline has no secure video path yet |
| L3 (software) | Android from the zips, with `gts3-widevine-l3.zip` | works: provisioned, licensed, Google's SD test stream decrypted and decoded on the hardware decoder (below) |
| L1 (hardware) | stock Android, LineageOS 24 on Samsung's kernel (even with an unlocked bootloader / tripped Knox) | works |
| L3 (software) | Waydroid (Android 13) | works: Bitmovin's Widevine demo plays in Android's browser |
| L3 (software) | Flatpak Firefox on pmOS | works: Bitmovin's Widevine demo plays |

**Nothing from Google is in this repository.** These steps fetch Google's
files from Google's own servers, under Google's licence, for use on your own
tablet. The same rule as for Samsung's firmware: never commit or mirror them.

## L1 or L3 in Android from the zips

L1 is the default. As long as content that demands the secure video path
can't play, an app that sees L1 may pick that HD and fail where L3 would
have played SD. To make Android report L3, install `gts3-widevine-l3.zip`
in OrangeFox; `gts3-widevine-l1.zip` switches back. Clear a streaming app's
data after a switch if it still behaves as before.

How: Samsung's Widevine HAL has Widevine's software CDM built in and falls
back to it when it can't load `liboemcrypto.so` (its L1 library). The L3 zip
binds an empty file over `/vendor/lib/widevine/liboemcrypto.so` through
gsi-init's vendor-bind (`/data/.gts3/vendor-bind/`, one line in its `BIND`
list); the L1 zip removes that line and the file. The HAL's
`FORCE_LEVEL3_OEMCRYPTO` environment variable is ignored in this production
build (tried with a `setenv` on the service).

Tested on the SM-T820 (LineageOS 24 from the microSD card, enforcing):
`securityLevel L3`, system ID 4445 (the HAL's 2019 Level3 library), Google's
provisioning server accepts it, an L3 licence from Google's test proxy, and
the "Tears of Steel" SD test stream (279 encrypted and 288 clear samples)
decrypted and decoded on `c2.v4l2.avc.decoder`, frames correct. The zips'
BIND handling keeps other vendor-bind entries.

## L1 on mainline (2026-12-01)

On the SM-T820 with kernel r25, Android on the SD card (our open vendor) and
Samsung's own 32-bit Widevine service (`drm@1.1-service.widevine`, from the
tablet's stock system) running by hand:

- MediaDrm reports **L1** (system ID 7176, max HDCP 2.2, OEMCrypto API 14);
- the device provisioned itself with Google's provisioning server;
- Google's Widevine test license server issued an L1 license
  (`PlayAllowed`);
- encrypted test video (Tears of Steel, 480p) went through MediaCrypto into
  the Venus hardware decoder: every encrypted sample decrypted, and the
  frames are correct.

What it took, besides the stack itself:

- kernel 0242: the Widevine TA is 64-bit and runs on `cmnlib64`, which the
  driver didn't load (the same fix made the fingerprint work);
- kernel 0243: commands that carry a buffer's physical address
  (`SEND_MODFD_CMD`), which every decrypt uses;
- in the open `libQSEEComAPI`: a 32-bit build with the fixed structures,
  copying command buffers that lie outside the shared buffer into it, and
  the fd-carrying sends;
- an open replacement for Qualcomm's `libcpion` (ION buffers), on the
  qseecom DMA-BUF heap;
- the keybox: the TA reads it from `/efs/widevine` through the listener
  daemon, so EFS has to be mounted there (read-only is enough).

Not done: the test video's key allows decrypting into normal memory; HD
content on real services needs the secure video path (protected buffers,
Venus secure mode, secure display) that mainline msm8996 doesn't have. On
Nura, Linux browsers only support Google's software CDM (L3, below); L1
there could only serve Android apps in Waydroid. The per-device keybox
survives an unlocked bootloader (L1 works on LineageOS 24 unlocked too).
Full details in [trustzone.md](trustzone.md).

## L3 in Waydroid (Android 13, arm64)

waydroid_script's Widevine has arm64 files only for Android 11, and takes them
from a third-party mirror. Instead, take Google's own Widevine L3 HAL from the
official Android 13 arm64 emulator image, which ships it in its vendor
partition:

1. Download `arm64-v8a-33_r09.zip` (1.6 GB, SHA-1
   `97b81c9eb787667e53d5ae9de428284e4f230259`) from the Android SDK repository,
   `https://dl.google.com/android/repository/sys-img/google_apis_playstore/`
   (listed in `sys-img2-3.xml` there; Android SDK licence).
2. `unzip arm64-v8a-33_r09.zip arm64-v8a/vendor.img`. It is a GPT disk image;
   partition 1 (`vendor`, ext4) starts at sector 2048:
   `dd if=arm64-v8a/vendor.img of=vendor-part.img bs=512 skip=2048 count=188416`.
3. Copy out four files without mounting:
   `debugfs -R "dump /<path> <out>" vendor-part.img` for
   - `bin/hw/android.hardware.drm-service.widevine`
   - `lib64/libwvaidl.so`
   - `etc/init/android.hardware.drm-service.widevine.rc`
   - `etc/vintf/manifest/manifest_android.hardware.drm-service.widevine.xml`
4. Install them into Waydroid's overlay, which is layered over Android's
   vendor partition: `/var/lib/waydroid/overlay/vendor/<same path>`, the
   binary mode 755, the rest 644, owned by root.
5. Restart Waydroid. `waydroid shell -- service list | grep -i drm` shows
   `android.hardware.drm.IDrmFactory/widevine`.

The rest of what it needs is already in Waydroid's LineageOS 20 image:
`libprotobuf-cpp-lite-3.9.1.so` in vendor and `android.hardware.drm-V1-ndk.so`
in the VNDK APEX. The device certificate is fetched online on first use.

## L3 in Firefox (Flatpak)

Firefox ships no Widevine for Linux on ARM64, so its "Play DRM-controlled
content" switch has nothing to download there. Asahi Linux's
[widevine-installer](https://github.com/AsahiLinux/widevine-installer) takes
the CDM from Google's ChromeOS browser image and patches it for normal glibc
systems. The CDM needs glibc 2.36 or newer, so it cannot load in pmOS's own
(musl) browsers, but it does in a Flatpak browser, which brings its own glibc:

1. `flatpak install --user flathub org.mozilla.firefox`
2. As the installer does: download
   `chromeos-lacros-arm64-squash-zstd-120.0.6098.0` (147 MB) from
   `https://commondatastorage.googleapis.com/chromeos-localmirror/distfiles/`,
   `unsquashfs lacros.squashfs 'WidevineCdm/*'`, then
   `python3 widevine_fixup.py squashfs-root/WidevineCdm/_platform_specific/cros_arm64/libwidevinecdm.so libwidevinecdm.so`
   (Widevine 4.10.2662.3; it supports 4K pages, so no memory permissions are
   weakened).
3. Put `libwidevinecdm.so` and `squashfs-root/WidevineCdm/manifest.json` into
   `~/.var/app/org.mozilla.firefox/widevine/gmp-widevinecdm/system-installed/`
   (a path the sandbox can see).
4. `flatpak override --user --env=MOZ_GMP_PATH=$HOME/.var/app/org.mozilla.firefox/widevine/gmp-widevinecdm/system-installed org.mozilla.firefox`
5. In the profile Firefox actually uses (`installs.ini`, usually
   `*.default-release` under `~/.var/app/org.mozilla.firefox/config/mozilla/firefox/`),
   add a `user.js` with the installer's preferences:

       user_pref("media.gmp-widevinecdm.version", "system-installed");
       user_pref("media.gmp-widevinecdm.visible", true);
       user_pref("media.gmp-widevinecdm.enabled", true);
       user_pref("media.gmp-widevinecdm.autoupdate", false);
       user_pref("media.eme.enabled", true);
       user_pref("media.eme.encrypted-media-encryption-scheme.enabled", true);

6. Restart Firefox. Widevine then appears under Add-ons > Plugins.
