#!/bin/sh
# Makes the Widevine level zips for TWRP / OrangeFox (twrp/update-binary-widevine):
# gts3-widevine-l3.zip switches the Android from these zips to Widevine L3
# (SD in apps, no secure-path HD that can't play yet), gts3-widevine-l1.zip
# back to L1 (the tablet's TrustZone, the default).
# usage: mkwidevinezip.sh <out dir>
set -eu
[ $# -eq 1 ] || { sed -n '2,6p' "$0" >&2; exit 1; }
OUT=$1
HERE=$(cd "$(dirname "$0")" && pwd)
W=$(mktemp -d); trap 'rm -rf "$W"' EXIT
mkdir -p "$OUT"
for m in l3 l1; do
	mkdir -p "$W/$m/META-INF/com/google/android"
	cp "$HERE/update-binary-widevine" "$W/$m/META-INF/com/google/android/update-binary"
	echo "# see update-binary" > "$W/$m/META-INF/com/google/android/updater-script"
	echo $m > "$W/$m/mode"
	rm -f "$OUT/gts3-widevine-$m.zip"
	(cd "$W/$m" && find . -exec touch -d 2026-01-01T00:00:00 {} + && zip -qrX "$OUT/gts3-widevine-$m.zip" META-INF mode)
	echo "$OUT/gts3-widevine-$m.zip"
done
