# Test 5: Android or Nura, each a zip you install like a ROM

Two zips for TWRP or OrangeFox, no PC needed:

- **Android**: LineageOS 24 (Android 17) on the open vendor, with
  fingerprint, hardware keystore and Widevine L1 built in.
- **Nura**: postmarketOS with Plasma.

Copy a zip to the microSD card and Install it. Both, side by side: put both
zips in one folder and Install the Nura zip. How to install:
[install.md](install.md).

**This is a test build. It erases the tablet's internal storage.**

## What changed since test 4

**Android** (until now: any GSI you brought yourself, SELinux permissive)

- **LineageOS 24.0** (Android 17, eyzner's vanilla GSI: no Google apps) is
  in the zip; another Android 15 to 17 GSI next to it replaces it.
- **SELinux enforcing**, as on a phone from a shop.
- **Fingerprint, hardware keystore and gatekeeper, Widevine L1**: the
  tablet's own TrustZone apps, with Samsung's libraries for them in the
  vendor image. Widevine L1 plays protected video up to 1080p on the
  hardware decoder.
- **Screen modes like stock** (mDNIe: Adaptive by default, Dynamic,
  Standard, Natural, Cinema, Reading; sunlight mode, colour calibration)
  under Settings, Display, LiveDisplay, and **automatic brightness** with the
  panel's real luminance (up to 500 cd/m² in high brightness mode).
- **Hardware video** up to 4K: the decoders report their real H.264, HEVC
  and VP9 levels; a codec opened without decoding (apps probe many) no
  longer uses up the video firmware's sessions until a restart.
- **5 GHz Wi-Fi** from the first start: Samsung's Wi-Fi board data is in
  the zip (for the SM-T820) when the tablet's own is gone.
- **Change only the system**, as on a Treble phone:
  `gts3-flash-gsi.zip` writes another GSI to Android's system partition
  and keeps the vendor, the data and the boot menu. OrangeFox also lists
  "Android system image" and "Android vendor image" under Install Image.

**Nura**

- Kernel r32: video decoding after codec probes (Firefox plays again), the
  Bluetooth UART clock leak on every suspend, screen modes (mDNIe) in the
  panel driver, the OrangeFox washed-out screen (#31).
- Device package r32: the charging screen like stock when the charger
  switches the tablet on, with lk2nd patch 0007
  ([battery](battery.md#switched-on-by-the-charger-the-charging-screen-like-stock));
  the battery percentage scaled like Samsung's at full; after LineageOS restarts to recovery, a normal start goes back to it
  (#32).
- **Fingerprint** for the lock screen and sudo (fprintd with the tablet's
  own fingerprint app; Samsung's libraries come from the tablet at install).
- Plasma's KWin 6.8.4 with the orientation fix and without the capability
  that broke the session bus on musl; UPower keeps the charging status.
  Smedio 3.6.

**OrangeFox** on kernel r32, in both zips (lk2nd's "orangefox" entry).

**lk2nd** with patch 0007, which tells Nura when the charger switched the
tablet on (for the charging screen).

## Files

| File | What it is |
|---|---|
| `gts3-test5-android.zip` | Android: install it in TWRP or OrangeFox |
| `gts3-test5-nura.zip` | Nura: install it in TWRP or OrangeFox; next to the Android zip, both |
| `gts3-flash-gsi.zip` | writes a GSI next to it to Android's system partition, nothing else |
| `lk2nd-gts3lwifi-odin.tar`, `lk2nd-gts3llte-odin.tar` | lk2nd v2 for Odin, only for a tablet without a recovery |
| `SHA256SUMS` | checksums |

## Tested (SM-T820 board without a screen)

- The Android zip, installed by OrangeFox on kernel r32 (onto the microSD
  card, so as not to erase the test board's own system): first start
  enforcing, all of the following working: fingerprint, keystore and
  gatekeeper services, Widevine L1 (license and playback on the hardware
  decoder, no frames dropped), LiveDisplay's four services switching every
  screen mode, automatic brightness, Wi-Fi on 2.4 and 5 GHz, Bluetooth,
  sensors, cameras, audio, GPS service, no crashes.
- The same installer run by TWRP 3.7.0's own tools (Awesometic's TWRP for
  the SM-T820, its programs on the mainline kernel): every partition written
  byte for byte.
- `gts3-flash-gsi.zip` in OrangeFox: found the GSI by its contents and
  wrote it byte for byte.
- The Nura zip in OrangeFox, alone and with the Android zip next to it (both
  installed side by side), onto the microSD card: Nura's root checked clean,
  the boot menu with Nura, Android and OrangeFox, Samsung's Wi-Fi board data
  and fingerprint libraries from the zip. That Nura started (kernel r32,
  device r32, KWin 6.8.4 and UPower 1.91.5 with the fixes, Smedio 3.6), no
  failed services, Plasma's compositor running, fingerprint daemon up, UPower
  "charging", screen mode Adaptive; on its first start the DSPs and the video
  decoder came up once their firmware was copied from the tablet. Android
  from the same layout: enforcing, TrustZone services, LiveDisplay, 5 GHz.
- lk2nd: the SM-T820's image is byte for byte the one the test board has
  started from since 2026-11-28 (charging screen, menu, every entry).

## Not tested yet

- Any screen: LineageOS's and Plasma's interface, the screen modes on a
  real panel.
- An install from TWRP running on its own (3.18) kernel.
- The SM-T825.
