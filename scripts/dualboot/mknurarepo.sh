#!/bin/sh
# Makes nura-repo/ for the Nura zip (mkdualbootzip.sh NURA_REPO=): the
# packages of a new release image that differ from the release before, so
# that the zip updates an installed Nura in place (update-binary,
# nura_update), and their index, signed with the build environment's key
# (the release images trust pmos@local-6b0482fe, run8's).
#
# usage: mknurarepo.sh <old manifest-apks.txt> <new manifest-apks.txt> <run dir> <out dir>
#   manifests: the release images' manifest-apks.txt (build-preview.py):
#     name version checksum arch origin source(local|mirror|meta) file sha256
#   run dir: the pmbootstrap work directory the new image was built from
#     (packages/*/aarch64 for local packages, cache_apk_aarch64 for mirror)
# Env: PMB (that run's pmbootstrap wrapper, default ~/build-run8.sh),
#   TAG (its builder image): the index is made and signed in its native
#   chroot, which has the key.
# Out: <out dir>/aarch64/*.apk + APKINDEX.tar.gz, <out dir>/add (packages new
# by name, apk add'ed after the upgrade). apk index warns that names are
# unsatisfiable: the delta's dependencies are on the installed Nura.
set -eu
[ $# -eq 4 ] || { sed -n '2,18p' "$0" >&2; exit 1; }
OLD=$1 NEW=$2 RUN=$3 OUT=$4
PMB=${PMB:-$HOME/build-run8.sh}
mkdir -p "$OUT/aarch64"
rm -f "$OUT"/aarch64/* "$OUT/add"
# name version of the old image, for the comparison
awk '{ print $1, $2 }' "$OLD" | sort > "$OUT/.old"
n=0
while read -r name ver _ _ _ src file sha; do
	case "$src" in local | mirror) ;; *) continue ;; esac
	grep -qx "$name $ver" "$OUT/.old" && continue
	f=
	if [ "$src" = local ]; then
		for d in "$RUN"/packages/*/aarch64; do [ -f "$d/$file" ] && f=$d/$file && break; done
	else
		[ -f "$RUN/cache_apk_aarch64/$file" ] && f=$RUN/cache_apk_aarch64/$file
	fi
	[ -n "$f" ] || { echo "not found: $file ($src)" >&2; exit 1; }
	[ "$(sha256sum "$f" | cut -d' ' -f1)" = "$sha" ] || { echo "checksum differs: $f" >&2; exit 1; }
	# the cache's names carry a hash: the repository has plain names
	cp "$f" "$OUT/aarch64/$name-$ver.apk"
	n=$((n + 1))
	grep -q "^$name " "$OUT/.old" || echo "$name" >> "$OUT/add"
done < "$NEW"
rm -f "$OUT/.old"
echo "$n packages differ"
[ "$n" -gt 0 ] || exit 0
# the index, signed, in the run's chroot (apk index, abuild-sign and the key)
S=$RUN/cache_distfiles/gts3-nurarepo
sudo rm -rf "$S" && sudo mkdir -p "$S" && sudo cp -r "$OUT/aarch64" "$S/"
cat > /tmp/gts3-nurarepo.sh <<'EOF'
set -eu
cd /var/cache/distfiles/gts3-nurarepo/aarch64
apk index --allow-untrusted --rewrite-arch aarch64 -o APKINDEX.tar.gz *.apk
abuild-sign -k "$(ls /home/pmos/.abuild/*.rsa | head -n 1)" APKINDEX.tar.gz
EOF
sudo cp /tmp/gts3-nurarepo.sh "$S/index.sh"
sudo chown -R "$(stat -c %u:%g "$RUN/cache_distfiles")" "$S"
"$PMB" chroot --add=abuild,apk-tools -- sh /var/cache/distfiles/gts3-nurarepo/index.sh
sudo cp "$S/aarch64/APKINDEX.tar.gz" "$OUT/aarch64/" && sudo chown "$(id -u):$(id -g)" "$OUT/aarch64/APKINDEX.tar.gz"
sudo rm -rf "$S"
tar tzf "$OUT/aarch64/APKINDEX.tar.gz" | grep SIGN
