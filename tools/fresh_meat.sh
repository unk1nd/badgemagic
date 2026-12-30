#!/bin/sh
# Turn factory badges into ours, one after the other: flash the firmware through the
# chip's bootloader, wait for the badge to start, send it a scene, and on to the next.
#
#   tools/fresh_meat.sh                          this build and gfx/unkind3.fx, asks after each badge
#   tools/fresh_meat.sh -1                       only one badge, no question
#   tools/fresh_meat.sh -s gfx/X.fx -f FILE.bin  another scene, another firmware
#
# For boards printed B1144C (CH582M, USB-C, two buttons). The factory firmware is gone for
# good. Needs wchisp and python3. A badge that runs our firmware already does not need this:
# use tools/fwupdate.py.
set -u
ROOT=$(cd "$(dirname "$0")/.." && pwd)
FW="$ROOT/fw/build-xecaz/badgemagic-ch582.bin"
SCENE="$ROOT/gfx/unkind3.fx"
ONCE=
usage() { sed -n '2,12s/^# \{0,1\}//p' "$0"; exit "$1"; }
die() { echo "fresh_meat: $*" >&2; exit 1; }
while getopts 1f:s:h o; do
	case $o in
	1) ONCE=1 ;;
	f) FW=$OPTARG ;;
	s) SCENE=$OPTARG ;;
	h) usage 0 ;;
	*) usage 2 ;;
	esac
done
shift $((OPTIND - 1))
[ $# -eq 0 ] || usage 2
trap 'echo; echo "Stopped. $n badge(s) done."; exit 130' INT
n=0

# everything that can be wrong here is found out before a badge is erased
command -v wchisp >/dev/null || die "wchisp is missing, see https://github.com/ch32-rs/wchisp"
command -v python3 >/dev/null || die "python3 is missing"
[ -f "$FW" ] || die "no firmware at $FW: build it with tools/build-fw-docker.sh (macOS) or tools/build-fw.sh"
[ -f "$SCENE" ] || die "no scene at $SCENE"
python3 "$ROOT/tools/fwupdate.py" "$FW" || die "that firmware file is not right"
python3 "$ROOT/tools/fxscene.py" "$SCENE" || die "that scene does not build"

# usb stamp: the mark of the firmware file; usb now: the mark of the badge that runs on USB, if any;
# usb port: what --send wants
usb() {
	python3 - "$ROOT/tools" "$FW" "$1" <<'PY'
import sys
sys.path.insert(0, sys.argv[1])
import fwupdate as u
if sys.argv[3] == "stamp":
    print("%04x" % u.stamp_of(open(sys.argv[2], "rb").read())[1])
elif sys.argv[3] == "now":
    r = u.badge_release()
    print("none" if r is None else "%04x" % r)
else:
    print("usb" if sys.platform == "darwin" else u.badge_hidraw() or "")
PY
}
STAMP=$(usb stamp) || die "cannot read the build mark of $FW"

echo
echo "This ERASES the factory firmware of every badge you put into its bootloader. It cannot be saved."
echo "Only for boards printed B1144C. One badge at a time."
printf 'Enter to start, Ctrl-C to stop. '
read -r _ || exit 1

while :; do
	echo
	echo "=== Badge $((n + 1)) ==="
	echo "Plug it in. Hold KEY2 (next to the USB socket), short C3 for a moment, let go."
	echo "Waiting for the bootloader ..."
	until info=$(wchisp info 2>&1); do sleep 0.5; done
	case $info in
	*CH582*) ;;
	*) echo "$info"; die "this chip is not a CH582: nothing was flashed" ;;
	esac
	if ! wchisp flash "$FW"; then
		echo "Flashing failed. The bootloader is still there: do the same again with this badge."
		sleep 1
		continue
	fi

	echo "Flashed. Waiting for the badge to start ..."
	i=0
	until [ "$(usb now)" = "$STAMP" ]; do
		i=$((i + 1))
		[ $i -eq 20 ] && echo "Not on USB yet. Allow the accessory if the computer asks, or short C3 once WITHOUT a button."
		sleep 0.5
	done
	sleep 3   # let it finish starting

	until port=$(usb port) && [ -n "$port" ] && python3 "$ROOT/tools/fxscene.py" "$SCENE" --send "$port"; do
		echo "The scene did not go through, trying again ..."
		sleep 2
	done
	n=$((n + 1))
	echo "Badge $n is done. The show should be on it now: the badge does not confirm it, so have a look."
	[ -n "$ONCE" ] && exit 0
	printf 'Do you have another one? [y/n] '
	while :; do
		read -r more || more=n
		case $more in
		[Yy]*) break ;;
		[Nn]*) echo "$n badge(s) done."; exit 0 ;;
		*) printf 'y or n? ' ;;
		esac
	done
	[ "$(usb now)" = none ] || echo "Unplug the finished one first ..."
	while [ "$(usb now)" != none ]; do sleep 0.5; done
done
