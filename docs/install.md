# Install guide

How to put **Android** (LineageOS 24 on the open vendor) or **Nura** (a full
Linux desktop, postmarketOS with Plasma), or both, on a Samsung Galaxy Tab
S3: copy a zip to the microSD card and install it in the recovery, like any
ROM. No PC needed, except once to put a recovery on a tablet that has none.

This is for **test 5 and later**. The setup script (a PC on Windows or
Linux), for your own user name and password in Nura, an encrypted Nura, or
LineageOS next to Nura: [install-script.md](install-script.md).

**These are test builds.** They work on the developers' tablets, but not
every model and screen has been tried. Read [What works](#what-works)
first, and please [report](#report) how it went.

## What you get

| Install | What's on the tablet |
|---|---|
| **the Android zip** | LineageOS 24 (Android 17, no Google apps) with fingerprint, Widevine L1 (HD streaming), screen modes, the whole internal storage |
| **the Nura zip** | Linux with the Plasma desktop: a browser, files, settings, Wi-Fi, Bluetooth, sound, cameras, the S-Pen, fingerprint |
| **the Nura zip, with the Android zip next to it** | both, side by side: you pick one at every start |

A recovery (OrangeFox) and a boot menu (lk2nd) come with each. Samsung's
partition table is never changed (the layouts are inside its partitions,
[details](partitions.md)), so going back to stock is just flashing
Samsung's firmware.

## What works

- **Android:** SELinux enforcing; fingerprint, hardware keystore, Widevine
  L1; hardware video up to 4K; Wi-Fi on 2.4 and 5 GHz, Bluetooth, sensors,
  cameras, sound, GPS; screen modes and automatic brightness. Tested on a
  board without a screen so far: the display is the least tested part.
- **Nura:** screen, touch, S-Pen, keyboard cover, Wi-Fi, Bluetooth, sound,
  cameras, hardware video, rotation, deep sleep, charging, fingerprint.
- **Not yet:** mobile data on the SM-T825 (LTE).

## 1. Before you start

- **Your model:** Settings → About tablet, or the label on the back.
  **SM-T820** (Wi-Fi) and **SM-T825** (LTE, it has a SIM slot). Other Tab S3
  variants (SM-T827) have never been tried.
- **Back up your files.** The install **erases the tablet's internal
  storage**: apps, photos, downloads, everything you saved on the tablet.
  The microSD card is not touched.
- **Charge the battery** to at least 50 %.
- **A microSD card** with about 3 GB free (exFAT or FAT32, as the tablet
  formats it).

## 2. A recovery (once)

The zips install from a custom recovery. You have one if you installed a
custom ROM before (TWRP), or one of the earlier test builds (lk2nd's
"orangefox" entry): skip to step 3.

On a stock tablet, put **TWRP** on it once, with a PC:

1. Download TWRP **for your model**: Awesometic's TWRP for the Tab S3
   (3.7.0, the one these zips are tested with), from his
   [LineageOS thread on XDA](https://forum.xda-developers.com/t/rom-unofficial-11-sm-t820-sm-t825-alpha-20210729-lineageos-18-1-for-galaxy-tab-s3.4293069/).
2. Turn the tablet off. Hold **Power + Volume Down + Home** until a warning
   screen appears, then press **Volume Up**: Samsung's *Download mode*.
3. **Windows:** in Odin (Samsung's flashing tool, with the
   [Samsung Android USB Driver](https://developer.samsung.com/android-usb-driver)),
   put the TWRP `.tar` in the **AP** slot, untick *Auto Reboot*, press
   Start. **Linux:** `heimdall flash --RECOVERY twrp.img --no-reboot`.
4. Start TWRP straight away: hold **Power + Volume Up + Home** until TWRP
   appears (otherwise the stock system may put its own recovery back).

## 3. Download the zips

From the [latest release](https://github.com/wh1ter0z3/gts3lwifi-mainline/releases),
copy to the microSD card, into **one folder**, without unzipping:

| File | For |
|---|---|
| `gts3-test5-android.zip` | Android |
| `gts3-test5-nura.zip` | Nura |

For both, copy both zips into the same folder.

## 4. Install

1. In TWRP or OrangeFox: **Install**, choose the zip (**the Nura zip** for
   both), swipe to confirm.
2. It erases the internal storage, makes the layout, writes the system(s),
   lk2nd and OrangeFox: about 5 minutes for Android, 10 for Nura, 15 for
   both. Don't switch the tablet off meanwhile.
3. **Reboot.**

## 5. First start

- **Android:** the first start takes several minutes (LineageOS sets
  itself up), then LineageOS's setup wizard.
- **Nura:** log in as `user` with the password `147147`, and change it
  (System Settings, or `passwd` in a terminal).
- **Both:** a normal start is Nura. For Android, hold **Volume Down**
  while switching on: lk2nd's menu, Volume keys to choose, Power to start.
  In Nura, `gts3-boot android` makes Android the normal start
  (`gts3-boot nura` back; `gts3-boot` lists the entries).

## Afterwards

- **OrangeFox:** hold **Volume Down** while switching on, choose
  "orangefox" in lk2nd's menu. Backups, wipes, and Install for zips.
- **Another Android (GSI):** copy an arm64 A/B system image of Android 15,
  16 or 17 (`.img` or `.img.xz`) and `gts3-flash-gsi.zip` into one folder,
  Install the zip in OrangeFox: it writes only the system partition and
  keeps the vendor, the data and the boot menu, as on a Treble phone. After
  a different Android than before, Wipe → Format Data.
- **Updating** (zips after test 5, also over a test 5 install): install the newer zip
  the same way, the Nura zip with the Android zip next to it if you have
  both. It finds your installation and updates it: your data, apps and
  files, Nura's settings and the boot menu's default stay. It writes the
  new vendor, kernels, recovery and lk2nd, updates Nura's packages in place,
  and writes the new Android system only over its own (a GSI you put on
  with `gts3-flash-gsi.zip` stays). An encrypted Nura is left as it is:
  update it from Nura. For a fresh install that erases everything, put an
  empty file named `gts3-fresh-install` next to the zip. Root (KernelSU)
  needs that release's KernelSU zip after an update.
- **Back to stock:** flash Samsung's firmware for your model with Odin.

## If something goes wrong

- **The install stops with an error:** nothing outside the internal storage
  was changed; read the message, fix it (a damaged download: get the zip
  again) and Install again.
- **It doesn't start:** hold Power about 10 seconds (the tablet restarts),
  then hold Volume Down for lk2nd's menu and pick another entry, or
  "orangefox" to install again.

## Report

Open an [issue](https://github.com/wh1ter0z3/gts3lwifi-mainline/issues)
with your model, which zip, what you did and what you saw. In OrangeFox:
Advanced → Copy Log saves the install log to the card; attach it.
