#!/bin/sh
# Galaxy Tab S3 sleep diagnosis: what keeps the tablet out of deep sleep (vmin).
#
# Takes a snapshot of the clocks, regulators, power domains, bus votes and
# active devices, sleeps 60 s, wakes, snapshots again, sleeps 60 s more and
# snapshots a third time; then shows the deep-sleep time of each sleep and
# what is still on after a wake that wasn't before. Run it on battery, with
# the screen on and unlocked, as a service so a dropped SSH doesn't stop it:
#
#   sudo systemd-run --unit=sleep-diag sh sleep-diag.sh
#   (wait about 4 minutes, wake the screen if it stays dark)
#   journalctl -u sleep-diag -o cat      the summary
#
# Everything ends up in /var/tmp/sleep-diag-<time>.tar.gz to send.
set -u

D=/sys/kernel/debug
OUT=/var/tmp/sleep-diag-$(date +%Y%m%d-%H%M%S)
mkdir -p "$OUT"

[ "$(id -u)" = 0 ] || { echo "run as root (sudo)"; exit 1; }
mountpoint -q $D || mount -t debugfs debugfs $D

snap() {
	s=$OUT/$1
	mkdir -p "$s"
	cat $D/clk/clk_summary > "$s/clk_summary" 2>/dev/null
	cat $D/regulator/regulator_summary > "$s/regulator_summary" 2>/dev/null
	cat $D/pm_genpd/pm_genpd_summary > "$s/genpd_summary" 2>/dev/null
	cat $D/interconnect/interconnect_summary > "$s/icc_summary" 2>/dev/null
	for f in $D/qcom_stats/*; do echo "== $f"; cat "$f"; done > "$s/qcom_stats" 2>/dev/null
	cat $D/wakeup_sources > "$s/wakeup_sources" 2>/dev/null
	for f in /sys/power/suspend_stats/*; do echo "$(basename "$f") $(cat "$f")"; done > "$s/suspend_stats" 2>/dev/null
	find /sys/devices -path '*/power/runtime_status' 2>/dev/null | while read -r f; do
		st=$(cat "$f" 2>/dev/null)
		[ "$st" = active ] && echo "${f%/power/runtime_status}"
	done | sort > "$s/runtime_active"
	# enabled clocks: name and enable count, from the indented tree
	awk 'NR > 3 && $2 ~ /^[0-9]+$/ && $2 > 0 { print $1, $2 }' "$s/clk_summary" | sort > "$s/clk_on"
	grep -E '^ *[a-z0-9_]+ +[0-9]+ +[0-9]+ ' "$s/regulator_summary" | awk '$2 > 0 { print $1, $2 }' | sort > "$s/reg_on" 2>/dev/null
	cat /sys/class/power_supply/sm5705-battery/capacity /sys/class/power_supply/sm5705-battery/voltage_now \
	    /sys/class/power_supply/sm5705-battery/current_now > "$s/battery" 2>/dev/null
}

vmin() { awk '/^== .*vmin/ { f = 1; next } /^== / { f = 0 } f && /Count/ { c = $2 } f && /Accumulated/ { a = $3 } END { printf "%s %s", c, a }' "$OUT/$1/qcom_stats"; }

sleep60() {
	n=$(journalctl -b -k --no-pager | grep -c 'PM: suspend exit')
	echo 0 > /sys/class/rtc/rtc0/wakealarm
	echo +60 > /sys/class/rtc/rtc0/wakealarm
	systemctl suspend -i
	i=0
	while [ "$(journalctl -b -k --no-pager | grep -c 'PM: suspend exit')" -le "$n" ] && [ $i -lt 300 ]; do
		sleep 1; i=$((i + 1))
	done
	sleep 20	# let the display and Wi-Fi settle
}

{
	echo "model: $(tr -d '\0' < /proc/device-tree/model)"
	echo "kernel: $(uname -r) $(uname -v)"
	cat /proc/cmdline
	echo "charger online: $(cat /sys/class/power_supply/sm5705-charger/online 2>/dev/null)"
	loginctl list-sessions --no-legend
	systemd-inhibit --list --no-legend 2>/dev/null
} > "$OUT/info"

snap 0-before
sleep60
snap 1-after-first
sleep60
snap 2-after-second
journalctl -b --no-pager > "$OUT/journal" 2>/dev/null
dmesg > "$OUT/dmesg"

set -- $(vmin 0-before) $(vmin 1-after-first) $(vmin 2-after-second)
echo "== deep sleep (vmin) in each 60 s sleep:"
echo "   first:  $(($3 - $1)) entries, $((($4 - $2) / 19200000)) s"
echo "   second: $(($5 - $3)) entries, $((($6 - $4) / 19200000)) s"
echo "== kwin atomic commit errors this boot: $(grep -c 'Atomic commit failed' "$OUT/journal")"
echo "== clocks on after the first wake, not before (name, count):"
comm -13 "$OUT/0-before/clk_on" "$OUT/1-after-first/clk_on" | sed 's/^/   /'
echo "== devices active after the first wake, not before:"
comm -13 "$OUT/0-before/runtime_active" "$OUT/1-after-first/runtime_active" | sed 's/^/   /'
echo "== regulators on after the first wake, not before:"
comm -13 "$OUT/0-before/reg_on" "$OUT/1-after-first/reg_on" | sed 's/^/   /'

tar -czf "$OUT.tar.gz" -C /var/tmp "$(basename "$OUT")"
echo "== all data: $OUT.tar.gz"
