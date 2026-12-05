#!/bin/sh
# Makes the KernelSU zips for TWRP / OrangeFox (twrp/update-binary-kernelsu):
# gts3-kernelsu-<release>.zip turns KernelSU on for the Android from these
# zips (kernelsu.ko and kernelsu.ko.kver into its data partition's .gts3),
# gts3-kernelsu-remove.zip turns it off again.
# usage: mkkernelsuzip.sh <kernelsu.ko> <kernel version (uname -v)> <ksu release> <out dir> <release>
#   kernelsu.ko: KernelSU's kernel/ built as a module against exactly that
#   kernel build (see docs/kernelsu.md)
set -eu
[ $# -eq 5 ] || { sed -n '2,9p' "$0" >&2; exit 1; }
KO=$1 KVER=$2 KSU=$3 OUT=$4 REL=$5
HERE=$(cd "$(dirname "$0")" && pwd)
W=$(mktemp -d); trap 'rm -rf "$W"' EXIT
mkdir -p "$W/on/META-INF/com/google/android" "$W/off/META-INF/com/google/android" "$OUT"
for d in on off; do
	cp "$HERE/update-binary-kernelsu" "$W/$d/META-INF/com/google/android/update-binary"
	echo "# see update-binary" > "$W/$d/META-INF/com/google/android/updater-script"
done
cp "$KO" "$W/on/kernelsu.ko"
printf '%s\nksu=%s\n' "$KVER" "$KSU" > "$W/on/kernelsu.ko.kver"
echo "this zip turns KernelSU off" > "$W/off/remove"
for d in on off; do
	n=gts3-kernelsu-$REL.zip; [ $d = off ] && n=gts3-kernelsu-remove.zip
	rm -f "$OUT/$n"
	(cd "$W/$d" && find . -exec touch -d 2026-01-01T00:00:00 {} + && zip -qrX "$OUT/$n" META-INF $(ls | grep -v META-INF))
	echo "$OUT/$n"
done
