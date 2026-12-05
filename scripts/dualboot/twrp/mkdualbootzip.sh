#!/bin/sh
# Makes the OrangeFox / TWRP dual boot installer zip (twrp/update-binary):
# the payload of `install-dualboot.sh --payload` except Nura's root (users
# put nura-root.img.xz next to the zip), lk2nd v2 for each model there is one
# of, a static aarch64 busybox (Alpine's busybox-static), a static aarch64
# xz (mkxz.sh: unpacks Nura's root on all cores, 5x busybox's xzcat), for GSI
# zips over 4 GB gsi-unzip (gsi branch, gsi/unzip64), gts3-firstsetup, and
# LineageOS's /data add-on (lineage/, addon.d/: run after LineageOS), and
# for an encrypted Nura cryptsetup (tools/cs/) and the unlock screen's
# packages (fde/), from mkfde.sh. pc/
# holds the PC setup scripts (setup.sh, setup.ps1: everything over adb, Linux
# and Windows) and the Linux installer that builds the image on the PC
# (install-dualboot.sh --zip).
# With NURA_ROOT=<nura-root.img.xz> (and NURA_TXT=<its name for the
# installer's messages>) a Nura zip: the root inside, installed alone like a ROM.
# FP_DIR=<dir with system/lib64 and vendor/lib64>: Samsung's fingerprint
# libraries for Nura, used when the tablet has none left (blobs/fingerprint).
# README=<file>: README.txt in the zip.
# NURA_REPO=<dir>: Nura's update, nura-repo/ in the zip: <dir>/aarch64 with
# the packages that changed since the release before and their index
# (APKINDEX.tar.gz, signed with the key the release images trust), and
# optionally <dir>/add, packages new in this release. On an installed Nura
# the zip updates it in place (update-binary, nura_update).
# usage: mkdualbootzip.sh <payload dir> <lk2nd dir> <busybox> <xz> <fde dir> <gsi-unzip|-> <out.zip>
#   lk2nd dir: lk2nd-gts3lwifi.img and/or lk2nd-gts3llte.img (v2)
set -eu
[ $# -eq 7 ] || { sed -n '2,16p' "$0" >&2; exit 1; }
PAY=$1 LK=$2 BB=$3 XZ=$4 FDE=$5 UNZ=$6 OUT=$7
# fde dir "-": no encrypted Nura (it needs the setup scripts anyway)
if [ "$FDE" != - ] && ! { [ -x "$FDE/cs/cryptsetup" ] && [ -s "$FDE/aarch64/APKINDEX.tar.gz" ]; }; then
	echo "no mkfde.sh output in $FDE" >&2
	exit 1
fi
HERE=$(cd "$(dirname "$0")" && pwd)
[ -f "$PAY/nura-boot.tar" ] && [ -f "$PAY/nura.env" ] || { echo "no payload in $PAY" >&2; exit 1; }
python3 - "$PAY" "$LK" "$BB" "$XZ" "$FDE" "$UNZ" "$HERE/update-binary" "$OUT" "$HERE/.." "${NURA_ROOT:-}" "${NURA_TXT:-}" "${FP_DIR:-}" "${README:-}" "${NURA_REPO:-}" <<'PY'
import hashlib, os, sys, zipfile
pay, lk, bb, xz, fde, unz, ub, out, dualboot, root, roottxt, fpdir, readme, repo = sys.argv[1:]
files = [(os.path.join(pay, f), f) for f in ("nura-boot.tar", "nura.env")]
if root:
    files.append((root, "nura-root.img.xz"))
    if roottxt:
        files.append((roottxt, "nura.txt"))
if readme:
    files.append((readme, "README.txt"))
if repo:
    if not os.path.isfile(os.path.join(repo, "aarch64", "APKINDEX.tar.gz")):
        sys.exit(f"no aarch64/APKINDEX.tar.gz in {repo}")
    for top, dirs, names in sorted(os.walk(repo)):
        dirs.sort()
        for f in sorted(names):
            src = os.path.join(top, f)
            files.append((src, "nura-repo/" + os.path.relpath(src, repo)))
if fpdir:
    for top, dirs, names in sorted(os.walk(fpdir)):
        dirs.sort()
        for f in sorted(names):
            src = os.path.join(top, f)
            files.append((src, "blobs/fingerprint/" + os.path.relpath(src, fpdir)))
# android/: our Android (vendor.img, Image.gz, initramfs, cmdline, dtb/) and
# the recovery on its kernel (recovery/)
for top, dirs, names in sorted(os.walk(os.path.join(pay, "android"))):
    dirs.sort()
    for f in sorted(names):
        src = os.path.join(top, f)
        files.append((src, os.path.relpath(src, pay)))
for m in ("gts3lwifi", "gts3llte"):
    p = os.path.join(lk, f"lk2nd-{m}.img")
    if os.path.isfile(p):
        files.append((p, f"lk2nd-{m}.img"))
tools = [(bb, "tools/busybox"), (xz, "tools/xz")] + ([(unz, "tools/gsi-unzip")] if unz != "-" else [])
# LineageOS's /data on android_data, run by the installer after LineageOS
tools += [(os.path.join(dualboot, "lineage", "update-binary-data"), "lineage/update-binary-data"),
          (os.path.join(dualboot, "lineage", "60-gts3-data.sh"), "addon.d/60-gts3-data.sh")]
# an encrypted Nura: cryptsetup for the recovery, the unlock screen's packages
if fde != "-":
    tools += [(os.path.join(fde, "cs", f), "tools/cs/" + f) for f in sorted(os.listdir(os.path.join(fde, "cs")))]
    files += [(os.path.join(fde, "aarch64", f), "fde/aarch64/" + f) for f in sorted(os.listdir(os.path.join(fde, "aarch64")))]
# Nura's one-time setup, for the staged install from a PC
tools += [(os.path.join(dualboot, "gts3-firstsetup"), "tools/gts3-firstsetup")]
hook = os.path.join(dualboot, "..", "..", "pmaports", "device-samsung-gts3lwifi", "20-gts3-dualboot.sh")
tools += [(os.path.join(dualboot, f), "pc/" + f) for f in ("setup.sh", "setup.ps1", "install-dualboot.sh", "gts3-layout")]
tools += [(hook, "pc/20-gts3-dualboot.sh")]
sums = []
with zipfile.ZipFile(out, "w", zipfile.ZIP_DEFLATED, allowZip64=False) as z:
    def add(src, name, mode):
        i = zipfile.ZipInfo(name, date_time=(2026, 1, 1, 0, 0, 0))
        # Nura's root is xz already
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
