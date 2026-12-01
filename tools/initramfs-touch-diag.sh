#!/bin/sh
# Galaxy Tab S3: does the touchscreen work in the initramfs, where the
# full-disk-encryption unlock screen runs (issue #33)? No encryption needed.
#
#   sudo sh initramfs-touch-diag.sh install    adds the check, rebuilds the initramfs
#   sudo reboot                                then keep tapping the screen from the
#                                              moment it lights up until the desktop
#   cat /var/log/gts3-touchdiag.log            the result
#   sudo sh initramfs-touch-diag.sh remove     takes it out again
#
# The check runs at the end of the initramfs, just before the real system
# starts (about where the unlock screen would be). It records the input
# devices, how udev labels them (the unlock screen's input library only
# uses a device labelled as a touchscreen), the kernel's touchscreen
# messages and, for 10 s, how many events each input device sends.
set -eu

HOOK=/etc/mkinitfs/hooks-cleanup/90-gts3-touchdiag.sh

[ "$(id -u)" = 0 ] || { echo "run as root (sudo)"; exit 1; }

case "${1:-}" in
install)
	mkdir -p "${HOOK%/*}"
	cat > "$HOOK" <<'EOF'
#!/bin/sh
# gts3 touch diagnosis (issue #33), from initramfs-touch-diag.sh
L=/tmp/gts3-touchdiag.log
{
	echo "== initramfs, uptime $(cut -d' ' -f1 /proc/uptime) s"
	echo "== modules"; lsmod 2>/dev/null | grep -iE "evdev|rmi|hid" || cat /proc/modules | grep -iE "evdev|rmi|hid"
	echo "== /proc/bus/input/devices"; cat /proc/bus/input/devices
	echo "== /dev/input"; ls -l /dev/input/ 2>&1
	echo "== udev labels"
	for e in /dev/input/event*; do
		echo "-- $e"
		udevadm info -q property -n "$e" 2>&1 | grep -E "^(NAME|ID_INPUT[A-Z_]*|ID_PATH)="
	done
	echo "== kernel"; dmesg | grep -iE "rmi4|rmi_|synaptics|touch|input:" | tail -40
	echo "== events in 10 s (keep tapping the screen)"
	for e in /dev/input/event*; do
		( n=$(timeout 10 cat "$e" 2>/dev/null | wc -c); echo "$e: $((n / 24)) events" ) &
	done
	wait
	echo "== done, uptime $(cut -d' ' -f1 /proc/uptime) s"
} > "$L" 2>&1
mkdir -p /sysroot/var/log 2>/dev/null && cp "$L" /sysroot/var/log/gts3-touchdiag.log 2>/dev/null || {
	mount -o remount,rw /sysroot && mkdir -p /sysroot/var/log && cp "$L" /sysroot/var/log/gts3-touchdiag.log
	mount -o remount,ro /sysroot
}
EOF
	chmod 755 "$HOOK"
	mkinitfs >/dev/null 2>&1
	echo "Added. Reboot and keep tapping the screen until the desktop; then: cat /var/log/gts3-touchdiag.log"
	;;
remove)
	rm -f "$HOOK"
	mkinitfs >/dev/null 2>&1
	echo "Removed."
	;;
*)
	echo "usage: sudo sh $0 install|remove" >&2
	exit 1
	;;
esac
