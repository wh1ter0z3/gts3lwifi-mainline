#!/bin/sh
# LTE test for the Galaxy Tab S3 LTE (SM-T825): modem, SIM, network, SMS and
# mobile data through IPA (kernel 7.3.1-r91, LTE test 2).
#
#   sudo sh lte-check.sh [--no-backup] [--apn <APN>]
#
#   --no-backup   skip the backup of the modem's partitions (done once, into
#                 ./t825-backup-<date>/, if no such folder exists yet)
#   --apn <APN>   also bring up mobile data with that APN (your operator's,
#                 e.g. "internet"), test it, and take it down again
#
# Writes everything to ./lte-check-<date>.log as well. IMEI, IMSI, ICCID,
# phone numbers, cell and area codes are masked in the log. Changes it makes:
# the backup folder, the log, and with --apn a NetworkManager connection
# "lte-test" (removed at the end). It loads the ipa module (blacklisted by
# the test kit) and restarts the modem once. It installs nothing.
set -u

BACKUP=1 APN=
while [ $# -gt 0 ]; do
	case $1 in
	--no-backup) BACKUP=0 ;;
	--apn) APN=${2:-}; shift ;;
	*) echo "unknown option $1"; exit 1 ;;
	esac
	shift
done

[ "$(id -u)" = 0 ] || { echo "run with sudo"; exit 1; }
if [ -z "${LTE_LOG:-}" ]; then
	LTE_LOG=$PWD/lte-check-$(date +%Y%m%d-%H%M).log
	export LTE_LOG
	set -- ${APN:+--apn "$APN"}
	[ "$BACKUP" = 0 ] && set -- "$@" --no-backup
	sh "$0" "$@" 2>&1 | tee "$LTE_LOG"
	echo
	echo "Log: $LTE_LOG"
	exit
fi

ok() { echo "  ok    $*"; }
bad() { echo "  FAIL  $*"; }
note() { echo "  --    $*"; }
have() { command -v "$1" >/dev/null 2>&1; }
indent() { sed 's/^/   /'; }
mask() {
	sed -E 's/[0-9A-Fa-f]{14,}/<masked>/g; s/\+?[0-9][0-9 -]{8,}[0-9]/<masked>/g' |
	sed -E "s/((Cell ID|Location Area Code|Tracking Area Code|LAC|TAC|cell id|location area code|tracking area code)[^:]*: *'?)[0-9A-Fa-fx]+/\\1<masked>/"
}

echo "== $(date)  $(tr -d '\0' < /proc/device-tree/model)"
echo "   kernel $(uname -r)  $(uname -v)"
have apk && apk info -v 2>/dev/null |
	grep -E '^(linux-postmarketos-qcom-msm8996|device-samsung-gts3lwifi|modemmanager|libqmi|networkmanager|spacebar)-[0-9]' | indent
grep -q 'samsung,gts3llte' /proc/device-tree/compatible 2>/dev/null ||
	bad "this is not the SM-T825 device tree (wrong DTB, or not a T825)"
apk info -v 2>/dev/null | grep -q '^linux-postmarketos-qcom-msm8996-7.3.1-r91' ||
	bad "the LTE test kernel (7.3.1-r91) is not installed"

echo "== Backup of the modem's partitions"
if [ "$BACKUP" = 0 ]; then
	note "skipped (--no-backup)"
elif ls -d "$PWD"/t825-backup-* >/dev/null 2>&1; then
	note "already there: $(ls -d "$PWD"/t825-backup-* | head -1)"
else
	B=$PWD/t825-backup-$(date +%Y%m%d-%H%M)
	mkdir -p "$B"
	for p in modemst1 modemst2 fsg fsc efs EFS persist; do
		[ -e /dev/disk/by-partlabel/$p ] || continue
		dd if=/dev/disk/by-partlabel/$p of="$B/$p.img" bs=1M 2>/dev/null &&
			ok "$p ($(du -h "$B/$p.img" | cut -f1))" || bad "$p"
	done
	(cd "$B" && sha256sum *.img > SHA256SUMS)
	note "copy $B off the tablet and keep it (it holds the IMEI and calibration)"
fi

echo "== Modem DSP"
RP=$(ls -d /sys/bus/platform/devices/2080000.remoteproc/remoteproc/remoteproc* 2>/dev/null | head -1)
if [ -n "$RP" ]; then
	[ "$(cat "$RP"/state)" = running ] && ok "modem DSP running" ||
		bad "modem DSP state: $(cat "$RP"/state)"
else
	bad "no modem DSP (MSS) in the device tree"
fi
for s in rmtfs tqftpserv ModemManager NetworkManager; do
	echo "   $s: $(systemctl is-active $s 2>/dev/null)"
done

echo "== Loading the IPA driver"
# The test kit blacklists ipa, so a crash while it starts can't repeat at every
# boot. Load it now, then restart the modem so that it signals "setup ready"
# to the loaded driver (the driver follows modem restarts).
if lsmod | grep -q '^ipa '; then
	note "ipa already loaded"
else
	sync
	note "loading ipa (if the tablet resets now, that is the result: say so; the next boot is normal)"
	sleep 2
	if modprobe ipa 2>&1 | indent; lsmod | grep -q '^ipa '; then
		ok "ipa loaded"
		if [ -n "$RP" ] && [ "$(cat "$RP"/state)" = running ]; then
			note "restarting the modem DSP so that it sets up the IPA"
			echo stop > "$RP"/state 2>/dev/null; sleep 3
			echo start > "$RP"/state 2>/dev/null
			for i in $(seq 1 60); do
				dmesg | grep -q 'IPA driver setup completed' && break
				sleep 1
			done
			echo "   modem: $(cat "$RP"/state)"
			systemctl restart ModemManager 2>/dev/null
			note "waiting 30 s for ModemManager to find the modem again"
			sleep 30
		fi
	else
		bad "modprobe ipa failed"
	fi
fi

echo "== IPA (the mobile data path)"
D=/sys/bus/platform/devices/6c0000.ipa
if [ -d "$D" ]; then
	ok "IPA device in the device tree"
	[ -e "$D/driver" ] && ok "ipa driver bound" || bad "ipa driver not bound (lsmod: $(lsmod | grep -c '^ipa ') ipa module)"
else
	bad "no IPA device (6c0000.ipa) in the device tree"
fi
dmesg | grep -E ' ipa |ipa 6c0000|bam_dma|rmnet' | tail -25 | indent
if dmesg | grep -q 'IPA driver setup completed'; then
	ok "IPA set up (the modem signalled it is ready)"
else
	bad "IPA not set up yet: no 'IPA driver setup completed' (the modem's ready signal never came)"
fi
ip -d link 2>/dev/null | grep -B1 -A2 -iE 'rmnet|ipa' | indent

echo "== QRTR services (modem node 0: DMS 2, NAS 3, WDS 1, UIM 11, WMS 5, IPA 49 or 0x31)"
if have qrtr-lookup; then
	timeout 10 qrtr-lookup 2>&1 | head -40 | indent
else
	note "qrtr-lookup missing (apk add qrtr)"
fi

echo "== QMI (IMEI etc. masked)"
if have qmicli; then
	for c in --dms-get-ids --dms-get-operating-mode --uim-get-card-status \
		 --nas-get-serving-system --nas-get-signal-strength; do
		echo "   -- qmicli $c"
		timeout 20 qmicli -d qrtr://0 $c 2>&1 | mask | head -30 | indent
	done
else
	note "qmicli missing (apk add libqmi)"
fi

echo "== ModemManager: SIM, network, SMS (numbers masked)"
if have mmcli; then
	timeout 20 mmcli -L 2>&1 | indent
	if timeout 20 mmcli -L 2>&1 | grep -q 'No modems'; then
		bad "ModemManager sees no modem; its log:"
		journalctl -b -u ModemManager --no-pager 2>/dev/null | grep -iE 'qrtr|qmi|modem|port|plugin|ipa|net' |
			tail -40 | mask | indent
	else
		timeout 20 mmcli -m any 2>&1 | mask | indent
		timeout 20 mmcli -m any --messaging-list-sms 2>&1 | mask | indent
		note "SMS: send one to the tablet's number and run this again; it should be listed above"
	fi
else
	bad "ModemManager not installed (apk add modemmanager)"
fi

echo "== Mobile data"
if [ -z "$APN" ]; then
	note "not tested: run again with --apn <your operator's APN>"
elif ! have nmcli; then
	bad "nmcli missing (NetworkManager)"
else
	nmcli c delete lte-test >/dev/null 2>&1
	nmcli c add type gsm ifname '*' con-name lte-test apn "$APN" connection.autoconnect no >/dev/null 2>&1 &&
		ok "NetworkManager connection lte-test (APN $APN)" || bad "could not add the NetworkManager connection"
	WIFI=$(nmcli -t -f DEVICE,TYPE,STATE d | awk -F: '$2=="wifi" && $3=="connected"{print $1}')
	[ -n "$WIFI" ] && note "Wi-Fi ($WIFI) is connected: the test sends its traffic through the mobile interface explicitly"
	OUT=$(timeout 90 nmcli c up lte-test 2>&1); RC=$?
	echo "$OUT" | indent
	if [ "$RC" = 0 ]; then
		sleep 3
		IF=$(nmcli -g GENERAL.IP-IFACE c show lte-test 2>/dev/null)
		[ -z "$IF" ] && IF=$(nmcli -t -f DEVICE,TYPE d | awk -F: '$2=="gsm"{print $1}')
		ok "connected; data interface: ${IF:-unknown}"
		ip addr show "$IF" 2>/dev/null | sed -E 's/inet6? [0-9a-f.:]+/inet <masked>/' | indent
		timeout 20 mmcli -m any --list-bearers 2>&1 | indent
		if [ -n "$IF" ]; then
			ping -c 5 -W 5 -I "$IF" 1.1.1.1 2>&1 | tail -3 | indent
			ping -c 3 -W 5 -I "$IF" one.one.one.one 2>&1 | tail -2 | indent
			if have curl; then
				T=$(curl -s -o /dev/null --interface "$IF" -m 60 -w '%{http_code} %{size_download} B in %{time_total} s, %{speed_download} B/s' \
					https://speed.cloudflare.com/__down?bytes=10000000 2>&1)
				echo "   download 10 MB: $T"
			fi
		fi
		dmesg | grep -iE 'ipa|rmnet|bam' | grep -v 'Stage-1' | tail -10 | indent
		nmcli c down lte-test >/dev/null 2>&1
	else
		bad "could not connect"
		journalctl -b -u ModemManager -u NetworkManager --no-pager 2>/dev/null |
			grep -iE 'bearer|gsm|modem|ipa|rmnet|qmi|wds|apn|lte-test' | grep -viE 'wlan|wifi|wireless|ssid|p2p' | tail -40 | mask | indent
		dmesg | grep -iE 'ipa|rmnet|bam' | grep -v 'Stage-1' | tail -15 | indent
	fi
	nmcli c delete lte-test >/dev/null 2>&1
fi

echo "== Done"
