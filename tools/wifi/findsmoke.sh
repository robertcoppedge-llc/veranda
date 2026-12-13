#!/bin/bash
# Find PC smoke test (branch wifi): Veranda Update's Check with the source "a PC on my network", in the
# modem-capable x16emu with the fake Zimodem (tools/wifi/fakezim.py, which dials ATC"host:port" to the
# laptop's package server here). The laptop is "192.168.4.50"; the kept address is stale (192.168.4.46).
#   tools/wifi/findsmoke.sh
# Runs: stale (Check: kept address fails, the /24 is tried, 192.168.4.50 found and kept, list read),
#       kept (Check: the kept address answers, no scan; it is dialled for the find and again for the list), find (Settings > Find PC: scan, found),
#       none (Check: no PC answers: the kept address stays, the usual message).
# Screenshots: D:\Vintage\tools\veranda\smoke\shots\find-<name>.png. Only the PIDs started here are stopped.
set -u
REPO=$(cd "$(dirname "$0")/../.." && pwd)
EMU=$HOME/ci-tools/x16modem/x16emu
ROM=/mnt/d/Vintage/tools/x16emu/linux-x86_64-r49/rom.bin
SDK=$HOME/veranda-build/work/sdk
PKG=$REPO/build/wsl-dist
SERVE=$REPO/build/wifi-serve
SHOTS=/mnt/d/Vintage/tools/veranda/smoke/shots
export PATH="$HOME/venv-veranda/bin:$HOME/ci-tools/cc65/bin:/usr/local/bin:/usr/bin:/bin"
export CC65_HOME=$HOME/ci-tools/cc65 LD_LIBRARY_PATH=$HOME/sdl2/lib SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy
[ -f "$SERVE/VERANDA/UPDATE.LST" ] || { echo "findsmoke: run tools/wifi/serve-package.sh first" >&2; exit 1; }
mkdir -p "$SHOTS"
make -s -C "$REPO/apps/update" all SDK="$SDK" OUT="$REPO/build/upd" CFLAGS=-DUP_SMOKE > /dev/null 2>&1 || { echo "findsmoke: build failed"; exit 1; }
fail=0
for name in stale kept find none; do
	D=$REPO/build/find-smoke/$name
	rm -rf "$D"; mkdir -p "$D/fs/VERANDA/.SYSTEM"
	cp -r "$PKG/VERANDA/." "$D/fs/VERANDA/"
	cp "$PKG/VERANDA/VERANDA.PRG" "$PKG/VERANDA/VERANDA.SYS" "$D/fs/" 2>/dev/null
	cp "$REPO/build/upd/Update.cvt" "$D/fs/AUTOSTART.cvt"
	pc=192.168.4.46; cmd=check; srv=1
	case $name in
		kept) pc=192.168.4.50 ;;
		find) cmd=find ;;
		none) srv=0 ;;
	esac
	printf 'source=pc\r\nrepo=veranda-x16/veranda\r\npc=%s:8644\r\n' $pc > "$D/fs/VERANDA/.SYSTEM/UPDATE.CFG"
	echo $cmd > "$D/fs/SMOKE.CMD"
	hport=$((31000 + RANDOM % 9000))
	spid=
	if [ $srv = 1 ]; then
		python3 -u "$SERVE/PC/update_server.py" "$SERVE" --port $hport --bind 127.0.0.1 > "$D/server.log" 2>&1 &
		spid=$!
	fi
	port=$((20000 + RANDOM % 9000))
	python3 -u "$REPO/tools/wifi/fakezim.py" --port $port --joined --dial "192.168.4.50:8644=$hport" --log "$D/fakezim.log" > "$D/fakezim.out" 2>&1 &
	fpid=$!
	sleep 0.7
	(cd "$D/fs" && exec "$EMU" -rom "$ROM" -prg VERANDA.PRG -run -echo -sound none -dump V \
		-uartclock 14.7456 -uart 9FE0 tcp:127.0.0.1:$port > "$D/console.txt" 2>&1) &
	epid=$!
	for i in $(seq 1 600); do
		grep -qa "UP SMOKE DONE" "$D/console.txt" && break
		kill -0 $epid 2>/dev/null || break
		sleep 0.5
	done
	sleep 1
	kill -TERM $epid 2>/dev/null || true
	for i in 1 2 3 4 5 6 7 8 9 10; do kill -0 $epid 2>/dev/null || break; sleep 0.3; done
	kill -KILL $epid 2>/dev/null || true
	kill $fpid 2>/dev/null || true
	[ -n "$spid" ] && kill $spid 2>/dev/null
	wait 2>/dev/null
	dump=$(ls -t "$D/fs"/dump*.bin 2>/dev/null | head -1)
	[ -n "$dump" ] && python3 -I -B "$SDK/tools/vram2png.py" --color "$dump" "$SHOTS/find-$name.png" >/dev/null && echo "findsmoke: $name: screenshot $SHOTS/find-$name.png"
	echo "findsmoke: $name: UPDATE.CFG now: $(tr '\r\n' '  ' < "$D/fs/VERANDA/.SYSTEM/UPDATE.CFG")"
	grep -a "DIAL" "$D/fakezim.log" | sed 's/^[0-9.]* /    fake: /' | awk '{print} NR==3{print "    ..."; exit}'
	echo "    fake: dials $(grep -ac DIAL "$D/fakezim.log")"
	grep -a "UPDATE.LST\|UP " "$D/console.txt" | sed 's/^/    console: /' | head -5
	now=$(grep '^pc=' "$D/fs/VERANDA/.SYSTEM/UPDATE.CFG" | tr -d '\r\n')
	nd=$(grep -ac DIAL "$D/fakezim.log")
	case $name in
		stale|find) [ "$now" = "pc=192.168.4.50:8644" ] || { echo "findsmoke: FAIL $name: not found/kept ($now)"; fail=1; } ;;
		kept) [ "$now" = "pc=192.168.4.50:8644" ] && [ "$nd" -ge 1 ] && ! grep -aq refused "$D/fakezim.log" || { echo "findsmoke: FAIL kept: $now, dials $nd (or a scan)"; fail=1; } ;;
		none) [ "$now" = "pc=192.168.4.46:8644" ] || { echo "findsmoke: FAIL none: kept address changed ($now)"; fail=1; } ;;
	esac
	grep -qa "UP SMOKE DONE" "$D/console.txt" || { echo "findsmoke: FAIL $name: did not finish"; fail=1; }
done
[ $fail = 0 ] && echo "findsmoke: PASS" || { echo "findsmoke: FAIL"; exit 1; }
