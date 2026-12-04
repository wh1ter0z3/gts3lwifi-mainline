#!/bin/sh
# Makes the Android zip: a ROM for OrangeFox / TWRP (twrp/update-binary)
# that installs Android alone on the tablet's internal storage, with lk2nd v2
# and OrangeFox: the open vendor (vendor.img), a GSI (system.img.xz, with
# system.txt: its name for the installer's messages), the mainline kernel
# with gsi-init (Image.gz, initramfs, cmdline, dtb/) and the recovery on that
# kernel (recovery/), lk2nd v2 for each model there is one of, a static
# aarch64 busybox and xz (as in mkdualbootzip.sh), and README.txt (what is
# in it, credits, licences and sources).
# usage: mkandroidzip.sh <android dir> <lk2nd dir> <busybox> <xz> <README.txt> <out.zip>
#   lk2nd dir: lk2nd-gts3lwifi.img and/or lk2nd-gts3llte.img (v2)
set -eu
[ $# -eq 6 ] || { sed -n '2,10p' "$0" >&2; exit 1; }
AND=$1 LK=$2 BB=$3 XZ=$4 README=$5 OUT=$6
HERE=$(cd "$(dirname "$0")" && pwd)
for f in Image.gz initramfs cmdline vendor.img system.img.xz system.txt recovery/ramdisk; do
	[ -s "$AND/$f" ] || { echo "no $f in $AND" >&2; exit 1; }
done
python3 - "$AND" "$LK" "$BB" "$XZ" "$README" "$HERE/update-binary" "$OUT" <<'PY'
import hashlib, os, sys, zipfile
android, lk, bb, xz, readme, ub, out = sys.argv[1:]
files = []
for top, dirs, names in sorted(os.walk(android)):
    dirs.sort()
    for f in sorted(names):
        src = os.path.join(top, f)
        files.append((src, "android/" + os.path.relpath(src, android)))
for m in ("gts3lwifi", "gts3llte"):
    p = os.path.join(lk, f"lk2nd-{m}.img")
    if os.path.isfile(p):
        files.append((p, f"lk2nd-{m}.img"))
files.append((readme, "README.txt"))
tools = [(bb, "tools/busybox"), (xz, "tools/xz")]
sums = []
# no zip64: the recoveries' unzip (and the 2 GiB of a release file)
with zipfile.ZipFile(out, "w", zipfile.ZIP_DEFLATED, allowZip64=False) as z:
    def add(src, name, mode):
        i = zipfile.ZipInfo(name, date_time=(2026, 1, 1, 0, 0, 0))
        # the system image is xz already
        i.compress_type = zipfile.ZIP_STORED if name.endswith(".xz") else zipfile.ZIP_DEFLATED
        i.external_attr = (0o100000 | mode) << 16
        h = hashlib.sha256()
        with open(src, "rb") as f, z.open(i, "w") as w:
            for chunk in iter(lambda: f.read(1 << 20), b""):
                h.update(chunk)
                w.write(chunk)
        return h.hexdigest()
    add(ub, "META-INF/com/google/android/update-binary", 0o755)
    z.writestr("META-INF/com/google/android/updater-script", "# see update-binary\n")
    for src, name in files:
        sums.append(f"{add(src, name, 0o644)}  {name}\n")
    for src, name in tools:
        sums.append(f"{add(src, name, 0o755)}  {name}\n")
    z.writestr("SHA256SUMS", "".join(sums))
print(out, os.path.getsize(out), "bytes;", len(files) + len(tools), "files")
PY
