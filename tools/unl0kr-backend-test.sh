#!/bin/sh
# Issue #33: the unlock screen of an encrypted Nura (unl0kr) on a real panel,
# tried without encryption. The desktop goes away for up to a minute while
# unl0kr runs with the chosen display backend; tap the on-screen keys (type
# abc, then Enter). What was typed ends up in /var/log/unl0kr-<backend>.out.
#
# usage: sudo sh unl0kr-backend-test.sh drm|fbdev
#   drm:   the device package's setting from r33 on
#   fbdev: unl0kr's default (what the unlock screen used in test 4 and 5)
set -eu
B=${1:-drm}
case "$B" in drm|fbdev) ;; *) echo "usage: $0 drm|fbdev" >&2; exit 2 ;; esac
[ "$(id -u)" = 0 ] || { echo "run it with sudo" >&2; exit 1; }
command -v unl0kr > /dev/null || apk add -q unl0kr
printf '[general]\nbackend=%s\n' "$B" > /run/unl0kr-$B.conf
rm -f /var/log/unl0kr-$B.out /var/log/unl0kr-$B.log
# outside this session: stopping the desktop ends the terminal it runs in
systemd-run -q --collect --unit=unl0kr-test-$B sh -c "
	systemctl stop display-manager; sleep 2
	timeout 60 unl0kr -v -C /run/unl0kr-$B.conf > /var/log/unl0kr-$B.out 2> /var/log/unl0kr-$B.log
	systemctl start display-manager"
echo "In a few seconds the desktop goes away and the unlock screen appears"
echo "(sideways: hold the tablet in landscape). Type abc on it and press Enter."
echo "The desktop comes back after Enter, or after a minute. Then post:"
echo "  sudo cat /var/log/unl0kr-$B.out; sudo tail -5 /var/log/unl0kr-$B.log"
