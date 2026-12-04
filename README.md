# Mainline Linux on the Samsung Galaxy Tab S3

[![Latest release](https://img.shields.io/github/v/release/wh1ter0z3/gts3lwifi-mainline?include_prereleases&label=latest%20release&color=brightgreen)](https://github.com/wh1ter0z3/gts3lwifi-mainline/releases)

Mainline Linux / postmarketOS on the Galaxy Tab S3. One build runs on both models, Wi-Fi and LTE.

**Install it:** [the install guide](docs/install.md): from test 5, a zip for Android or Nura that installs in the recovery like any ROM; the setup script for Windows or Linux is still there: [install-script.md](docs/install-script.md).

**Latest:** [dual boot test 4](https://github.com/wh1ter0z3/gts3lwifi-mainline/releases/tag/dualboot-test4) — one setup script, five setups (Nura, Android, LineageOS, alone or side by side), all of the internal storage, full-disk encryption, a 20 times faster install.

> **Android: for daily use, take LineageOS 24.** Our open Android (our open vendor plus a GSI, on the mainline kernel) is back in work: LineageOS 23.2 now runs on it with SELinux enforcing, fingerprint, hardware keystore and Widevine L1, but it isn't released yet ([status](#android-lineageos-232-on-our-open-vendor)).

**Testing note:** the developer's own SM-T820 is a bare board without its display panel, so what this page reports as tested on it doesn't cover the screen, touch or S-Pen; those come from testers with complete tablets.

**Community:** [XDA thread](https://xdaforums.com/t/os-kernel-linux-7-3-t820-t825-mainline-linux-nura-postmarketos-plasma-android-lineageos-dual-boot.4809979/), [Telegram group](https://t.me/+J_vEuef2Xk1iZGE9) for chat, quick help and testing. Bugs and test results go to [GitHub issues](https://github.com/wh1ter0z3/gts3lwifi-mainline/issues), so they don't get lost in the chat.

- SoC: Qualcomm APQ8096 (SM-T820) / MSM8996 (SM-T825), Snapdragon 820; PMICs PM8994 + PM8004
- Storage: eMMC (not UFS)
- Boot chain: Samsung S-Boot -> lk2nd -> Linux
- Kernel: Linux 7.3.1 with the [msm8996-mainline](https://gitlab.com/msm8996-mainline/linux) patches rebased
  (see [docs/kernel-7.3.md](docs/kernel-7.3.md)), packaged as postmarketOS `linux-postmarketos-qcom-msm8996`
  with our patches (`pmaports/`)

## Dual boot (test)

Nura (postmarketOS with Plasma) and an Android side by side on internal
storage, plus OrangeFox on our kernel. lk2nd picks one at every start, and
they switch without a PC. [How it works](docs/dual-boot.md),
[what goes where](docs/partitions.md),
[release notes](docs/release-notes-dualboot-test4.md).

Both Androids keep Nura, so the choice is only which Android:

| | **Our open Android** | **LineageOS 24** |
|---|---|---|
| Install | [dual-boot-install.md](docs/dual-boot-install.md) | [lineage-dual-boot-install.md](docs/lineage-dual-boot-install.md) |
| What you install | our release zip plus a GSI you pick ([TrebleDroid's](https://github.com/TrebleDroid/treble_experimentations/releases) is what we test) | the [LineageOS 24 zip](https://github.com/jaydens-tasty-slop/tabs3-lineageos/releases), unchanged, plus our small add-on |
| Android version | any arm64 A/B GSI: 15, 16 or 17 | Android 17 |
| Kernel | our mainline Linux 7.3.1, the same one Nura runs | Samsung's 3.18 |
| Vendor | our open vendor, built from AOSP 15 source, no Samsung blobs | the LineageOS vendor |
| Updates | swap the GSI yourself; the vendor and kernel come from us | its own updater; our add-on survives it |
| Hardware | GPU, hardware video, audio, Wi-Fi, Bluetooth, sensors, cameras, GPS; the display is unproven | a finished ROM developed on a working tablet, so its display and hardware are known to work; only the dual boot part is new |
| Switching | `gts3-boot` from either system, or lk2nd's menu | lk2nd's menu through the recovery path |

**Take LineageOS 24.** The open Android in test 4 is unfinished: on real
tablets touch doesn't follow the screen's rotation, among other problems. Try
it only to test the open vendor, not as an Android to use. Its newer state
(not released yet) is below.

## Android: LineageOS 23.2 on our open vendor

Work in progress since 2026-12-02: MisterZtr's LineageOS 23.2 GSI (Android
16, TrebleDroid based) on our open vendor
([android_device_samsung_gts3](https://github.com/wh1ter0z3/android_device_samsung_gts3))
and this kernel (linux r29), started by gsi-init (`gsi` branch). Tested on an
SM-T820, Android on the microSD card. Not in a
release yet.

| | State |
|---|---|
| SELinux | enforcing |
| Stability | 25,000-event monkey soak and 33 h uptime without a crash or ANR |
| Deep sleep | 0.8 % awake over 25 h on battery |
| GPU, hardware video | Mesa freedreno; H.264, HEVC, VP8, VP9 decode, H.264 encode |
| Audio | speakers with the stock-like tuning (as on Nura), built-in mics |
| Wi-Fi, Bluetooth | 5 GHz, country from the tablet's sales code; Bluetooth on |
| Sensors, GPS, cameras | accelerometer, gyroscope, magnetometer, light; GNSS HAL; both cameras take photos |
| Battery, performance, thermal | level and charging; Pixel's power HAL (touch and launch boosts) and thermal HAL |
| Clock | right from boot (the RTC can't be set; the offset is shared with Nura) |
| **Fingerprint** | enrolled in Settings, unlocks the lock screen |
| **Hardware keystore, gatekeeper** | keys and the PIN in TrustZone, like stock |
| **Widevine** | **L1, plays**: Google's Widevine test streams in an ExoPlayer app (the player most streaming apps use), SD 854x380 and HD 1280x570 on the hardware decoder, no dropped frames; Firefox plays Widevine too (it only asks for L3). Content whose licence demands hardware-secure decoding (often premium HD) fails after its clear intro: that needs the secure video path, which mainline doesn't have for this chip |
| Not tested yet | the panel, touch and S-Pen, headphones, Bluetooth pairing, MTP, a GPS fix, LTE on the SM-T825 |
| Not done | hall sensor (cover), Vulkan |

The vendor image stays free of Samsung's files: the fingerprint, keystore,
gatekeeper and Widevine parts are the tablet's own, copied from its stock
firmware into the vendor image at install time (`tzkit/` in the vendor tree).

## Models

One kernel and one device package boot both models: the package carries both
device trees and lk2nd picks the one whose msm-id (291 SM-T820, 246 SM-T825)
and board-id (board revisions 00/02/04/05, all listed) match the tablet. The SM-T825
device tree (`dts/msm8996-samsung-gts3llte.dts`) includes the SM-T820 one and
only changes the SoC ID, the modem memory and the pins TrustZone may own.

| Model | State |
|---|---|
| SM-T820 (Wi-Fi, `gts3lwifi`) | main target, everything below is tested on it |
| SM-T825 (LTE, `gts3llte`) | boots to KDE (first report 2026-10-31); an SM-T825Y installed with the dual boot installer boots Nura to Plasma with its panel and touchscreen working (issue #23); on Linux 7.3.1 (current `main` + modem branch) a tester reports a smooth UI, and Wi-Fi and audio working from boot (2026-11-07); modem off in `main` until tested (branch `t825-modem` turns it on, [lte](https://github.com/wh1ter0z3/gts3lwifi-mainline/blob/t825-modem/docs/lte.md)); top speakers left out until checked |

## Status

Works = tested on hardware. Details and test notes are in `docs/`.

| Area | Status | Notes |
|---|---|---|
| **System** | | |
| Boot, CPU (4 cores), cpufreq | Works | |
| CPU idle | Works | cluster and system retention; deeper states refused by the firmware ([cpuidle](docs/cpuidle.md)) |
| Thermal | Works | [thermal](docs/thermal.md) |
| eMMC | Works | HS400 |
| microSD | Works | UHS-I (SDR104); hot-plug not tested |
| Reboot, power-off | Works | through PS_HOLD, PSCI hangs in Samsung's TrustZone ([reboot](docs/reboot.md)) |
| Suspend | Works | s2idle with deep sleep (RPM vmin) on every suspend, Wi-Fi and Bluetooth on; on an SM-T820 a 21 h sleep kept the battery at 100%, and every 60 s sleep is 55-60 s of vmin; plugging in a charger wakes the tablet (kernel r18); kernel r23 fixes a Bluetooth UART clock leak per suspend. ([suspend](docs/suspend.md)) |
| **Display and input** | | |
| Display | Works | colours, brightness, blank/unblank; HBM (outdoor brightness) through the panel's `hbm` attribute ([display](docs/display.md)) |
| Screen modes (mDNIe) | Works (untested on a screen) | Samsung's screen modes, Adaptive by default as on stock, plus sunlight, night and accessibility modes, in `/sys/class/mdnie/mdnie`; LineageOS's LiveDisplay drives them (patch 0249) |
| GPU (Adreno 530) | Works | freedreno, OpenGL ES 3.1 ([gpu](docs/gpu.md)) |
| Vulkan | WIP | Mesa's Vulkan driver (turnip) covers Adreno 6xx and newer, not the 530; a driver for it is in development, conformance tests running |
| Touchscreen | Works | [input](docs/input.md) |
| S-Pen | Works | pressure, hover, side button ([input](docs/input.md)) |
| Power, Volume, Home keys | Works | |
| Book Cover Keyboard | Works | hotplug through the MUIC; a key press wakes the tablet ([input](docs/input.md)) |
| Back/Recent touch keys | Works | Recent opens Present Windows; lights time out ([input](docs/input.md)) |
| **Connectivity** | | |
| Wi-Fi | Works | 2.4 and 5 GHz ([wifi](docs/wifi.md)) |
| Bluetooth | Works | [bluetooth](docs/bluetooth.md) |
| USB device mode | Works | network, serial, storage |
| USB host / OTG, USB 3 | Works | 5 Gbit/s as a host ([usb](docs/usb.md)) |
| USB-C power (PD) | Works | 5 V / 3 A or 9 V / 1.65 A sink, 5 V / 1.5 A source ([usb](docs/usb.md)) |
| GPS / GNSS | Works | through geoclue (modem DSP in the main DT, gnss-share `qmi_loc` driver), first fix 2.5-8 min after boot. Off on the SM-T825 until tested ([gnss](docs/gnss.md)) |
| LTE modem, SIM (SM-T825) | WIP | its stock LTE modem image fits the memory layout both models share; branch `t825-modem` boots it, untested. SIM, registration and SMS should work over QMI/ModemManager; no mobile data: the modem's data path (IPA v2.5) has no mainline driver ([lte](https://github.com/wh1ter0z3/gts3lwifi-mainline/blob/t825-modem/docs/lte.md)) |
| **Power** | | |
| Battery gauge | Works | the percentage scaled like Samsung's so that a full charge shows 100% (the charger often reports full while the gauge reads 90-95%), kept across boots (kernel r22) ([battery](docs/battery.md)) |
| Charging | Works | Samsung's 4.30 V and temperature limits, up to 2.7 A; opt-in 9 V AFC / QC 2.0; while plugged in the battery shows as charging, as on Android (our `pmaports/upower`); switched on by the charger, it only charges like stock, and holding the power key starts the system (needs lk2nd patch 0007) ([battery](docs/battery.md#switched-on-by-the-charger-the-charging-screen-like-stock)) |
| Flash LED | Works | as a torch |
| **Multimedia** | | |
| Speakers (4), headphones, microphones, headset mic | Works | jack detection and centre button tested on the T820; the speakers sound like stock (the stock speaker processing re-created from measurements) ([audio](docs/audio.md)) |
| Video decode / encode (Venus) | Works | decode H.264, HEVC, VP8, VP9, bit-exact (with the stream's crop, patch 0182) and stable under `tests/venus-stress.sh` (parallel decoders, encode during decode, killed decodes, seeks, resolution changes); real time up to 1536p. Encode H.264 and HEVC, 4K30 HEVC from the camera. Limits: 4K HEVC decode about 20 fps and 4K H.264 encode about 27 fps; 10-bit HEVC untested. Apps: GStreamer players by themselves, mpv with `--hwdec=v4l2m2m-copy` (FFmpeg, bit-exact), YouTube in [Smedio](https://github.com/wh1ter0z3/smedio) (package recipe in its repo); not Firefox yet ([venus](docs/venus.md)) |
| Cameras (front, rear) | Works | rear 13 MP with autofocus, front 5 MP, through libcamera (`pmaports/libcamera` for AF) ([camera](docs/camera.md)) |
| **Sensors** | | |
| Accelerometer, gyroscope, magnetometer | Works | auto-rotate with iio-sensor-proxy; KWin rotation fixes in `pmaports/kwin`; no compass heading yet ([sensors](docs/sensors.md)) |
| Light sensor | Works | lux through iio-sensor-proxy; KWin auto-brightness is off by default and needs training (patch 0077, [sensors](docs/sensors.md)) |
| Cover (hall) sensor | Not yet | test DT `dts/test/test-hall.dts`, untested; can go into the main DT once tested on a tablet with its cover |
| Grip sensor (SM-T825) | Not yet | test DT `dts/test/test-sar.dts`; nothing reads it without the modem |
| **Software** | | |
| postmarketOS with Plasma (Wayland) | Works | installed on the eMMC behind lk2nd; build and install it yourself, Plasma or console: [install-pmbootstrap](docs/install-pmbootstrap.md) (our original manual install: [pmos-install](docs/pmos-install.md)) |
| TrustZone: fingerprint, keystore, Widevine L1 | Fingerprint works on Nura and on our Android; hardware keystore and Widevine L1 on our Android (not released) | Samsung's TrustZone apps load and run on mainline through our open `libQSEEComAPI` ([trustzone](docs/trustzone.md)). **Fingerprint** (Egis ET510, Home key): works on Nura through fprintd (enrol in Plasma's settings, unlock the lock screen; Samsung's HAL runs in `gts3-fpd` through libhybris, its libraries copied from the tablet's own stock system by the installer) and on our Android (LineageOS 23.2, enrol in Settings, lock screen unlock; LineageOS's AIDL HAL over Samsung's); both need linux r24+ for the 64-bit common library the fingerprint TA needs (the old "42") ([fingerprint](docs/fingerprint.md)). **Keystore and gatekeeper**: on our Android, keys and the PIN live in TrustZone (Samsung's skeymast app), as on stock. **Widevine**: L1 on our Android, installed from the tablet's stock firmware: provisioned and licensed by Google's servers, it plays Widevine SD and HD test streams in ExoPlayer and in Firefox (content that requires hardware-secure decoding needs the secure video path, missing on mainline); L3 works today in Waydroid and Flatpak Firefox ([widevine](docs/widevine.md)) |
| Hardware encryption (eMMC ICE) | Works | the eMMC's inline crypto engine (ICE v2.1) through blk-crypto: fscrypt with `inlinecrypt` runs on it, in the standard AES-256-XTS format; kernel r16, tested on an SM-T820. Nothing is encrypted by default yet, and the dual boot layout's loop devices don't pass it through ([encryption](docs/encryption.md)) |
| Waydroid (Android 13) | Works | Android apps on Linux, GPU-accelerated; an extra, not a stock Android replacement; optional `-waydroid` subpackage ([waydroid](docs/waydroid.md)) |

## In `main` since test 4

Fixed or added after dual boot test 4 (2026-11-24); they ship in the next
test release:

- **Video decoding after codec probes** (kernel r30, patch 0248): a codec
  opened and closed without decoding anything (Firefox and other apps probe
  dozens) never freed its slot in the video firmware, and after 16 of them no
  video decoded or encoded until a restart. Fixed: Firefox plays again.
- **Charging screen like stock**: switched on by the charger, the tablet only
  charges and shows the level; holding the power key starts the system,
  unplugging switches it off (device package r30, lk2nd patch 0007)
  ([battery](docs/battery.md#switched-on-by-the-charger-the-charging-screen-like-stock)).
- **Battery percentage at full** scaled like Samsung's (kernel r22, device r31).
- **Charging status while plugged in** stays "charging", as on Android, so a
  boot from a weak USB port no longer powers an empty tablet off (`pmaports/upower`).
- **Bluetooth UART clock leak** on every suspend fixed (kernel r23, patch 0241).
- **LineageOS layout (option 5)**: after LineageOS restarts to recovery, a
  normal start goes back to LineageOS (device r32, issue #32).
- **`tools/sleep-diag.sh`**: measures deep sleep per suspend and lists what
  stays on after a wake.

## Needs testing

- **Suspend on a tablet with a screen**: run `tools/sleep-diag.sh` on battery
  (instructions at the top of the script) and attach its output to an issue.
- **The charging screen on a real panel**: the splash text and the screen
  going dark.

Merged on 2026-11-06 after testing on an SM-T820 only (7.3.1 kernel). Reports
from either model help, the SM-T825 most of all:

- **Linux 7.3.1 on the SM-T825**: a tester's report on 2026-11-07 (branch
  `t825-modem`, which is `main` plus the modem): boots, smooth UI, Wi-Fi and
  audio work from boot. Still to check there: sensors and auto-rotate (with
  `pmaports/kwin`, whose fix removes the snow during the rotation animation),
  camera, video.
- **GPS** (PR #9): the moved modem DSP and ADSP/SLPI memory on the SM-T825
  (GPS stays off there), the modem's battery cost, a real fix through stock
  geoclue on either model.
- **Back/Recent touch keys** (PR #13), **headphone jack and headset mic**
  (PR #14), **GPU memory clock** (PR #15): tested on an SM-T820 from RAM
  boots; still to check as installed packages, and on an SM-T825.
- **HEVC decode** (PR #12): the SM-T825, and 10-bit video.
- **Battery temperature from its thermistor** (patches 0172-0174): the
  tables reproduce the stock kernel's readings, and on an SM-T820 the battery
  read 24.4-24.6 C charging at +1.5 A from a 9 V PD charger (health Good; the
  register read 42.2 C there). Still to check: a warm battery, the 1.4 A
  limit near the charger, the SM-T825 ([battery](docs/battery.md#battery-temperature-from-the-thermistors-0172-0174)).
- **Video on the SM-T825**: `tests/venus-stress.sh` (makes its own clips;
  run as root; about an hour, `SOAK=20` shortens it).
- **The SM-T825's modem** (branch `t825-modem`, not in `main`): that it boots
  its own LTE image, then SIM, registration and SMS ([test steps](https://github.com/wh1ter0z3/gts3lwifi-mainline/blob/t825-modem/docs/lte.md#test-on-an-sm-t825)).

## Layout

- `dts/` - device trees for both models (the SM-T825 one includes the SM-T820 one), plus test variants; the panel temperature channel is still test-only
- `pmaports/` - postmarketOS device package (with the optional Waydroid subpackage and GNSS), the kernel patches, libcamera with autofocus, KWin with rotation fixes, iio-sensor-proxy with a restart fix, and gnss-share with a QMI LOC driver
- `lk2nd/` - lk2nd device entries for the Wi-Fi and LTE models
- `scripts/` - regenerate the kernel patch, build tester packages
- `tools/` - on-device debugging aids: the sleep diagnosis (`sleep-diag.sh`), MMIO and PMIC (SPMI) register access, manual PCIe link retrain, TLMM pin sampling, RT5508 amplifier probe, GNSS test helper and QMI LOC client
- `kernel/` - out-of-tree kernel additions (panel, fuel gauge, charger and MUIC drivers, bindings, Kconfig snippet)
- `docs/` - notes per subsystem, the postmarketOS install, tester instructions and boot logs

## lk2nd

Samsung's bootloader only accepts lk2nd when it is packed like a stock boot
image ([docs/lk2nd.md](docs/lk2nd.md), packing script in `scripts/`). There
is one image per model for now: `lk2nd-gts3lwifi.img` (SM-T820, in the GitHub
releases) and `lk2nd-gts3llte.img` (SM-T825).

## Debugging without a display or UART

lk2nd can keep the kernel log in RAM across a reset:

    fastboot --cmdline "console=ttyMSM0,115200 lk2nd.pass-ramoops=zap" boot boot.img
    # after the reset, back in lk2nd:
    fastboot oem ramoops console
    fastboot get_staged console.txt

The AP debug UART is BLSP2 UART2 on TLMM GPIO 4 (TX) / 5 (RX), 1.8 V, 115200 8N1
(`dts/test/test-A-uart.dts`). Pad locations on the board are not known yet.

## Licence

Device tree files: BSD-3-Clause (see SPDX headers). The kernel patch applies to
the GPL-2.0 Linux kernel. Packaging files follow postmarketOS pmaports (MIT).
No firmware blobs, stock images or schematics are included in this repository.
