#!/bin/sh
# Makes the secure video test kit (kit/update-binary): gts3-secure-video-test.zip
# (install), gts3-secure-video-revert.zip, the Widevine test player and the
# tester's notes, in one folder.
# usage: mkkit.sh <Image.gz> <dtb dir> <vendor dir> <Gts3WvTest.apk> <out dir>
#   Image.gz: the kernel with the secure-video patches (kernel/)
#   dtb dir: Android's device trees, apq8096-samsung-gts3lwifi.dtb and
#     msm8996-samsung-gts3llte.dtb (the kernel's, with Android's watchdog node)
#   vendor dir: the files the kit replaces, under their paths in /vendor, from
#     a vendor build with the secure-video changes (modules without debug info)
set -eu
[ $# -eq 5 ] || { sed -n '2,11p' "$0" >&2; exit 1; }
IMG=$1 DTBS=$2 VEND=$3 APK=$4 OUT=$5
HERE=$(cd "$(dirname "$0")" && pwd)
W=$(mktemp -d); trap 'rm -rf "$W"' EXIT
for d in in out; do
	mkdir -p "$W/$d/META-INF/com/google/android"
	cp "$HERE/update-binary" "$W/$d/META-INF/com/google/android/update-binary"
	echo "# see update-binary" > "$W/$d/META-INF/com/google/android/updater-script"
done
echo install > "$W/in/mode"
echo revert > "$W/out/mode"
mkdir -p "$W/in/kernel/dtb"
cp "$IMG" "$W/in/kernel/Image.gz"
for m in apq8096-samsung-gts3lwifi msm8996-samsung-gts3llte; do
	[ -s "$DTBS/$m.dtb" ] || { echo "no $DTBS/$m.dtb" >&2; exit 1; }
	cp "$DTBS/$m.dtb" "$W/in/kernel/dtb/"
done
cp -r "$VEND" "$W/in/vendor"
mkdir -p "$OUT"
for d in in out; do
	n=gts3-secure-video-test.zip; [ $d = out ] && n=gts3-secure-video-revert.zip
	rm -f "$OUT/$n"
	(cd "$W/$d" && find . -exec touch -d 2026-01-01T00:00:00 {} + && zip -qrX "$OUT/$n" META-INF $(ls | grep -v META-INF))
	echo "$OUT/$n"
done
cp "$APK" "$OUT/gts3-widevine-test.apk"
cp "$HERE/README.txt" "$OUT/README.txt"
(cd "$OUT" && sha256sum gts3-secure-video-test.zip gts3-secure-video-revert.zip gts3-widevine-test.apk > SHA256SUMS)
