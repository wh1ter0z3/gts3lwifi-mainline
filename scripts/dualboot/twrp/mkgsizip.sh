#!/bin/sh
# Makes the GSI zip: for OrangeFox, writes a GSI next to it to android_system
# only (update-binary-gsi), with the static aarch64 busybox and xz of
# mkandroidzip.sh and its README.txt.
# usage: mkgsizip.sh <busybox> <xz> <README.txt> <out.zip>
set -eu
[ $# -eq 4 ] || { sed -n '2,5p' "$0" >&2; exit 1; }
HERE=$(cd "$(dirname "$0")" && pwd)
python3 - "$1" "$2" "$3" "$HERE/update-binary-gsi" "$4" <<'PY'
import hashlib, os, sys, zipfile
bb, xz, readme, ub, out = sys.argv[1:]
sums = []
with zipfile.ZipFile(out, "w", zipfile.ZIP_DEFLATED, allowZip64=False) as z:
    def add(src, name, mode):
        i = zipfile.ZipInfo(name, date_time=(2026, 1, 1, 0, 0, 0))
        i.compress_type = zipfile.ZIP_DEFLATED
        i.external_attr = (0o100000 | mode) << 16
        data = open(src, "rb").read()
        z.writestr(i, data)
        return hashlib.sha256(data).hexdigest()
    add(ub, "META-INF/com/google/android/update-binary", 0o755)
    z.writestr("META-INF/com/google/android/updater-script", "# see update-binary\n")
    for src, name, mode in ((readme, "README.txt", 0o644), (bb, "tools/busybox", 0o755), (xz, "tools/xz", 0o755)):
        sums.append(f"{add(src, name, mode)}  {name}\n")
    z.writestr("SHA256SUMS", "".join(sums))
print(out, os.path.getsize(out), "bytes")
PY
