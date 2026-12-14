#!/bin/bash
# The menu bar's Wi-Fi icon, in x16emu with the fake Zimodem.
#
#   tools/wifi/iconsmoke.sh
#
# Needs the package in build/wsl-dist (tools/wifi/build.sh) and, in that package,
# the kernel and SHELL.cvt from this tree (the icon lives in both). Run in WSL.
# Joined, not joined, saved-but-down, no UART, then a joined run that hovers and
# clicks (ICON.TST). Screenshots: <SHOTS>/wifi-icon-*.png
set -e
REPO=$(cd "$(dirname "$0")/../.." && pwd)
PKG=${PKG:-$REPO/build/wsl-dist}
EMU=${EMU:-$HOME/ci-tools/x16modem/x16emu}
ROM=${ROM:-/mnt/d/Vintage/tools/x16emu/linux-x86_64-r49/rom.bin}
SHOTS=${SHOTS:-/mnt/d/Vintage/tools/veranda/smoke/shots}
export PATH="$HOME/venv-veranda/bin:$HOME/ci-tools/cc65/bin:/usr/local/bin:/usr/bin:/bin"
export LD_LIBRARY_PATH="${LD_LIBRARY_PATH:-$HOME/sdl2/lib}"
export SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy
[ -x "$EMU" ] || { echo "iconsmoke: no $EMU" >&2; exit 1; }
[ -f "$PKG/VERANDA/VERANDA.PRG" ] || { echo "iconsmoke: no package at $PKG (tools/wifi/build.sh)" >&2; exit 1; }
[ -f "$PKG/VERANDA/SHELL.cvt" ] || { echo "iconsmoke: the package has no SHELL.cvt" >&2; exit 1; }
mkdir -p "$SHOTS"
fail=0

# bits of the 16x15 icon at x, as a hex string (the foreground bitmap)
icon_bits() {
	python3 - "$1" "$2" <<'PY'
import sys
sys.path.insert(0, sys.argv[1].rsplit("/", 1)[0] if False else "")
dump, xs = sys.argv[1], int(sys.argv[2])
# tools/vram2png.py's dump layout, inlined so this script stands alone
raw = open(dump, "rb").read()
v = raw[len(raw) - 132878:]
comp = 131072 + 256 + 512
layers = [v[comp + 7 * i:comp + 7 * i + 7] for i in range(2)]
video = v[131072]
on = [bool(video & 0x10), bool(video & 0x20)]
bm = [i for i in range(2) if on[i] and layers[i][0] & 0x04]
if not bm:
    sys.exit("no bitmap")
b = bm[-1]
base = (layers[b][2] >> 2) << 11
stride = 640 // 8
out = []
for y in range(15):
    row = 0
    for dx in range(16):
        x = xs + dx
        if v[base + y * stride + x // 8] & (0x80 >> (x % 8)):
            row |= 1 << dx
    out.append("%04x" % row)
print(" ".join(out))
PY
}

run() {
	local name="$1" fopt="$2" tst="$3" uart="$4"
	local D=/tmp/iconsmoke/$name
	rm -rf "$D"
	mkdir -p "$D/fs"
	cp -a "$PKG/." "$D/fs/"
	# The loader reads VERANDA.SYS from the current directory. The desktop's
	# files stay in VERANDA/ (the shell, the apps).
	cp "$D/fs/VERANDA/VERANDA.PRG" "$D/fs/VERANDA/VERANDA.SYS" "$D/fs/"
	rm -f "$D/fs/VERANDA/.SYSTEM/ICON.TST" "$D/fs/VERANDA/.SYSTEM/DUMP.TST"
	mkdir -p "$D/fs/VERANDA/.SYSTEM"
	if [ "$tst" = tst ]; then
		echo x > "$D/fs/VERANDA/.SYSTEM/ICON.TST"
	elif [ "$tst" != stay ]; then
		# the shell exits through the emulator once the icon is up, which
		# is what writes dump.bin (a signal does not). A byte, so the
		# directory entry is a real file.
		echo x > "$D/fs/VERANDA/.SYSTEM/DUMP.TST"
	fi
	local port=$((20000 + RANDOM % 20000))
	local uarg=()
	if [ "$uart" != nouart ]; then
		python3 -u "$REPO/tools/wifi/fakezim.py" --port $port $fopt --log "$D/fakezim.log" > "$D/fakezim.out" 2>&1 &
		echo $! > "$D/fpid"
		sleep 0.4
		uarg=(-uartclock 14.7456 -uart 9FE0 tcp:127.0.0.1:$port)
	fi
	(cd "$D/fs" && exec "$EMU" -rom "$ROM" -prg VERANDA.PRG -run -echo -sound none \
		-dump V "${uarg[@]}" > "$D/console.txt" 2>&1) &
	echo $! > "$D/epid"
	local i
	for i in $(seq 1 180); do
		sleep 0.5
		if [ "$tst" = tst ]; then
			grep -q "VERANDA WIFI RUNNING" "$D/console.txt" && break
		elif [ "$tst" = stay ]; then
			grep -q "WIFI ICON NOW JOINED" "$D/console.txt" && break
		else
			grep -q "WIFI ICON AT " "$D/console.txt" && break
		fi
		kill -0 $(cat "$D/epid") 2>/dev/null || break
	done
	sleep 1.2
	kill -TERM $(cat "$D/epid") 2>/dev/null || true
	for i in 1 2 3 4 5 6 7 8 9 10; do kill -0 $(cat "$D/epid") 2>/dev/null || break; sleep 0.3; done
	kill -KILL $(cat "$D/epid") 2>/dev/null || true
	if [ -f "$D/fpid" ]; then kill $(cat "$D/fpid") 2>/dev/null || true; wait $(cat "$D/fpid") 2>/dev/null || true; fi
	wait $(cat "$D/epid") 2>/dev/null || true
	local dump
	dump=$(ls -t "$D/fs"/dump*.bin 2>/dev/null | head -1)
	if [ -n "$dump" ]; then
		python3 -I -B "$REPO/tools/vram2png.py" --color "$dump" "$SHOTS/wifi-icon-$name.png" >/dev/null \
			&& echo "iconsmoke: $name: $SHOTS/wifi-icon-$name.png"
		echo "$dump" > "$D/dump"
	else
		echo "iconsmoke: $name: no dump"
		# the click run stays up to launch the app, so it has no dump
		if [ "$name" != click ] && [ "$name" != later ]; then
			fail=1
		fi
	fi
	echo "iconsmoke: $name: $(grep -a "WIFI ICON" "$D/console.txt" | tr '\n' ' ')"
}

run joined --joined notst uart
run down "" notst uart
run saved --saved-down notst uart
run none "" notst nouart
run click --joined tst uart
run later "--join-after 8" stay uart

check() {
	local name="$1" want="$2"
	local c=/tmp/iconsmoke/$name/console.txt
	grep -q "$want" "$c" || { echo "iconsmoke: FAIL $name: wanted $want"; fail=1; }
	grep -q "WIFI ICON AT " "$c" || { echo "iconsmoke: FAIL $name: no place"; fail=1; }
	local x
	x=$(grep -a "WIFI ICON AT " "$c" | head -1 | awk '{print $4}')
	if [ -z "$x" ] || [ "$x" -lt 400 ] || [ "$x" -gt 630 ]; then
		echo "iconsmoke: FAIL $name: icon x '$x' is not on the bar's right"
		fail=1
	fi
	echo "$x" > /tmp/iconsmoke/$name/x
}

check joined "WIFI ICON JOINED Pringles"
check down "WIFI ICON DOWN"
check saved "WIFI ICON DOWN"
check none "WIFI ICON NONE"
check later "WIFI ICON DOWN"
grep -q "WIFI ICON JOINED" /tmp/iconsmoke/down/console.txt && { echo "iconsmoke: FAIL down: reported joined"; fail=1; }
grep -q "WIFI ICON JOINED" /tmp/iconsmoke/saved/console.txt && { echo "iconsmoke: FAIL saved: reported joined"; fail=1; }
grep -q "WIFI ICON HOVER Pringles" /tmp/iconsmoke/click/console.txt || { echo "iconsmoke: FAIL click: no hover name"; fail=1; }
grep -q "WIFI ICON CLICK" /tmp/iconsmoke/click/console.txt || { echo "iconsmoke: FAIL click: the icon did not open"; fail=1; }
grep -q "VERANDA WIFI RUNNING" /tmp/iconsmoke/click/console.txt || { echo "iconsmoke: FAIL click: Veranda Wi-Fi did not start"; fail=1; }
grep -q "WIFI ICON DOWN" /tmp/iconsmoke/later/console.txt || { echo "iconsmoke: FAIL later: did not start down"; fail=1; }
grep -q "WIFI ICON NOW JOINED Pringles" /tmp/iconsmoke/later/console.txt || { echo "iconsmoke: FAIL later: the icon did not follow the join"; fail=1; }

bj=$(icon_bits "$(cat /tmp/iconsmoke/joined/dump)" "$(cat /tmp/iconsmoke/joined/x)")
bd=$(icon_bits "$(cat /tmp/iconsmoke/down/dump)" "$(cat /tmp/iconsmoke/down/x)")
echo "iconsmoke: joined bits $bj"
echo "iconsmoke: down   bits $bd"
if [ "$bj" = "$bd" ]; then echo "iconsmoke: FAIL: joined and down icons are the same"; fail=1; fi
case "$bj" in *[!0\ ]*) ;; *) echo "iconsmoke: FAIL: joined icon is blank"; fail=1;; esac
case "$bd" in *[!0\ ]*) ;; *) echo "iconsmoke: FAIL: down icon is blank"; fail=1;; esac

[ $fail = 0 ] && echo "iconsmoke: PASS" || { echo "iconsmoke: FAIL"; exit 1; }
