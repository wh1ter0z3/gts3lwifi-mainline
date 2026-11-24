#!/system/bin/sh
# Smoke test of the vendor on a booted tablet: one line per part, ok or FAIL.
# Run as root (adb root, or gsi-init's shell on port 23):
#   adb push vtest/smoke.sh /data/local/tmp/ && adb shell sh /data/local/tmp/smoke.sh
# Wi-Fi is switched on for the scan (and left on).
pass=0 fail=0
check() {	# <name> <ok?> <detail>
	if [ "$2" = 1 ]; then s=ok; pass=$((pass + 1)); else s=FAIL; fail=$((fail + 1)); fi
	printf '%-11s %-4s %s\n' "$1" "$s" "$3"
}
yes() { [ -n "$1" ] && echo 1 || echo 0; }
svc() { [ "$(getprop init.svc.$1)" = running ] && echo 1 || echo 0; }

check boot "$( [ "$(getprop sys.boot_completed)" = 1 ] && echo 1 || echo 0)" "Android $(getprop ro.build.version.release), kernel $(uname -r) $(uname -v | cut -d' ' -f1)"
n=$(cut -d' ' -f1 /proc/modules | wc -l)
check modules "$( [ "$n" -gt 100 ] && echo 1 || echo 0)" "$n loaded"
rp=""; ok=1
for d in /sys/class/remoteproc/remoteproc*; do
	[ -e "$d/name" ] || continue
	st=$(cat "$d/state"); rp="$rp $(cat "$d/name" | sed 's/^[0-9a-f]*\.//'):$st"
	[ "$st" = running ] || ok=0
done
check remoteproc "$ok" "${rp# }"
gl=$(dumpsys SurfaceFlinger 2>/dev/null | grep -m1 -E '^GLES:' | cut -c1-70)
check gpu "$(yes "$(echo "$gl" | grep -i freedreno)")" "$gl"
check display "$(svc vendor.hwcomposer-3)" "composer $(getprop init.svc.vendor.hwcomposer-3), $(dumpsys SurfaceFlinger --display-id 2>/dev/null | head -1 | cut -c1-40)"
b=$(dumpsys battery 2>/dev/null)
lv=$(echo "$b" | sed -n 's/^ *level: //p'); st=$(echo "$b" | sed -n 's/^ *status: //p')
check battery "$( [ -n "$lv" ] && [ "$lv" -gt 0 ] && echo 1 || echo 0)" "level $lv, status $st, health HAL $(getprop init.svc.vendor.health-gts3)"
ns=$(dumpsys sensorservice 2>/dev/null | grep -c '^0x0000000[0-9a-f])')
check sensors "$( [ "$ns" -ge 4 ] && echo 1 || echo 0)" "$ns ($(dumpsys sensorservice 2>/dev/null | grep '^0x0000000[1-4])' | sed 's/^[^)]*) *//; s/ *|.*//' | tr '\n' ',' | sed 's/,$//'))"
bt=$(dumpsys bluetooth_manager 2>/dev/null | grep -m1 -E '^ *state:' | sed 's/^ *//')
check bluetooth "$(yes "$(echo "$bt" | grep ON)")" "$bt, $(dumpsys bluetooth_manager 2>/dev/null | grep -m1 -E '^ *address:' | sed 's/^ *//')"
cmd wifi set-wifi-enabled enabled >/dev/null 2>&1; sleep 6; cmd wifi start-scan >/dev/null 2>&1; sleep 8
sc=$(cmd wifi list-scan-results 2>/dev/null | tail -n +2)
n24=$(echo "$sc" | awk '$2>=2400 && $2<2500' | grep -c .); n5=$(echo "$sc" | awk '$2>=5000' | grep -c .)
check wifi "$( [ $((n24 + n5)) -gt 0 ] && echo 1 || echo 0)" "$n24 networks on 2.4 GHz, $n5 on 5 GHz; board $(dmesg | grep -m1 -o 'board_file api [0-9] bmi_id [^ ]* crc32 [0-9a-f]*' | sed 's/.*crc32/crc32/')"
nc=$(dumpsys media.camera 2>/dev/null | sed -n 's/.*Number of camera devices: *//p' | head -1)
check camera "$( [ "${nc:-0}" -ge 2 ] && echo 1 || echo 0)" "${nc:-0} cameras, provider $(getprop init.svc.vendor.camera.provider.libcamera)"
vd=$(for v in /sys/class/video4linux/video*; do cat $v/name; done 2>/dev/null | grep -c -i -E 'venus|qcom-venus')
check video "$( [ "$(svc android-hardware-media-c2-v4l2)" = 1 ] && [ "$vd" -ge 2 ] && echo 1 || echo 0)" "Codec2 V4L2 service $(getprop init.svc.android-hardware-media-c2-v4l2), $vd Venus nodes"
af=$(dumpsys media.audio_flinger 2>/dev/null | grep -c -E '^Output thread')
check audio "$( [ "$af" -ge 1 ] && echo 1 || echo 0)" "$af output threads, card: $(cat /proc/asound/cards 2>/dev/null | sed -n '2p' | sed 's/^ *//' | cut -c1-40)"
check gnss "$(svc vendor.gnss-gts3)" "HAL $(getprop init.svc.vendor.gnss-gts3), rmtfs $(getprop init.svc.vendor.rmtfs)"
check usb "$(svc vendor.usb_default)" "USB HAL $(getprop init.svc.vendor.usb_default)"
check lights "$(svc vendor.light-gts3)" "$(ls /sys/class/backlight 2>/dev/null | tr '\n' ' ')"
cr=$(logcat -d -b crash 2>/dev/null | grep -c 'FATAL\|Fatal signal\|>>> ')
check crashes "$( [ "$cr" = 0 ] && echo 1 || echo 0)" "$cr in the crash log"
dead=$(getprop | grep -E '^\[init\.svc\.' | grep -E 'restarting|stopping' | sed 's/^\[init\.svc\.//; s/\].*//' | tr '\n' ' ')
check services "$( [ -z "$dead" ] && echo 1 || echo 0)" "${dead:-none restarting}"
echo "avc denials: $(dmesg | grep -c 'avc:  denied') (SELinux $(getenforce))"
echo "$pass ok, $fail FAIL"
