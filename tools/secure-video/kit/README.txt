Galaxy Tab S3 secure video test kit
===================================

What it tests: Widevine content that needs a secure decoder (most streaming
services' HD) on the mainline kernel and the open vendor. The video is
decrypted by the tablet's own Widevine (TrustZone) into protected memory,
decoded by the video hardware in a secure session and shown through the
display's secure path. Before this kit such content stopped after a short
clear intro, or the apps fell back to SD.

You need: the Android from the test5 zips (the open vendor with a GSI,
LineageOS 24 recommended) with Widevine L1 set up, OrangeFox from the same
zips, and a working screen. Not for LineageOS zips with their own vendor.

Install
1. Start OrangeFox (lk2nd's "orangefox" entry).
2. Install gts3-secure-video-test.zip.
3. Start Android. Install gts3-widevine-test.apk (a file manager can do it).

Test
1. Open "Gts3WvTest". It plays Google's Widevine test stream and prints a
   status line every 5 seconds: what it shows tells us how it went.
   - The default stream is plain Widevine (no secure decoder needed).
   - For the secure decoder, start it from a PC:
       adb shell am start -n org.gts3.wvtest/.MainActivity --es stream securedecode
     and also with "--es stream secure" (the strictest licence).
2. Does the picture show? Does it move? Sound? Any freeze or restart?
3. If you have streaming apps (Prime Video, Netflix): does HD play, is the
   picture there or black? Prime Video needs to be installed with
       adb install -i com.android.vending <apk>
   to start without Google Play. Clear an app's data after installing the
   kit: some keep the result of an earlier failed check.

Please send: your model (SM-T820 or SM-T825), what you saw (a photo of the
test player's screen helps), and if you can, the logs:
    adb logcat -d > logcat.txt
    adb shell dmesg > dmesg.txt   (needs root; skip if it fails)

If the tablet restarts on its own during playback, note when: that is a
protection fault (the hardware refusing an access), exactly what we need to
know about.

Back to how it was: gts3-secure-video-revert.zip in OrangeFox. The kit kept
everything it replaced in /gts3/android/sv-backup on the boot partition.
KernelSU, if you use it, doesn't load with the kit's kernel (it needs a
module for that exact kernel build); the revert brings it back.
