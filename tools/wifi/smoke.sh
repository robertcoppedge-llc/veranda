#!/bin/bash
# Smoke test of Veranda Wi-Fi against the fake Zimodem (tools/wifi/fakezim.py), in
# x16emu with the UART back-end (veranda-x16/x16-emulator, branch modem, 97ffc0e),
# headless, real time. Run in WSL after tools/wifi/build.sh (it needs the SDK and
# kernel that build left: ~/veranda-build/work/sdk, build/wsl-dist/kernel).
#
#   tools/wifi/smoke.sh [NAME:STOP ...]     default: the whole script plus screenshot stops
#
# Each NAME:STOP is one emulator run of the test build (-DWIFI_TEST -DWIFI_STOP=STOP;
# 99 = the whole script; 20 = stop in the password box), a screenshot
# <SHOTS>/wifi-NAME.png at the end. Only the emulator and fake started here are stopped
# (by their PIDs). Results: build/wifi-smoke/<NAME>/ (console.txt, fakezim.log).
set -e
REPO=$(cd "$(dirname "$0")/../.." && pwd)
SDK=${SDK:-$HOME/veranda-build/work/sdk}
EMU=${EMU:-$HOME/ci-tools/x16modem/x16emu}
ROM=${ROM:-/mnt/d/Vintage/tools/x16emu/linux-x86_64-r49/rom.bin}
SHOTS=${SHOTS:-/mnt/d/Vintage/tools/veranda/smoke/shots}
KERNEL=$REPO/build/wsl-dist/kernel
export PATH="$HOME/venv-veranda/bin:$HOME/ci-tools/cc65/bin:/usr/local/bin:/usr/bin:/bin"
export CC65_HOME=$HOME/ci-tools/cc65 LD_LIBRARY_PATH=$HOME/sdl2/lib SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy
[ -x "$EMU" ] || { echo "smoke: no $EMU (see tools/wifi/README.md)" >&2; exit 1; }
[ -f "$KERNEL/VERANDA.PRG" ] || { echo "smoke: run tools/wifi/build.sh first" >&2; exit 1; }
RUNS=${*:-"full:99 scan:1 badjoin:2 password:20 bootup:0 bootdown:0 bootnone:0"}
mkdir -p "$SHOTS"
fail=0
for run in $RUNS; do
	name=${run%%:*} stop=${run#*:}
	D=$REPO/build/wifi-smoke/$name
	rm -rf "$D"; mkdir -p "$D/b" "$D/fs/VERANDA/.SYSTEM"
	make -s -C "$REPO/apps/wifi" all SDK="$SDK" OUT="$D/b" CFLAGS="-DWIFI_TEST -DWIFI_STOP=$stop $([ "${name#boot}" != "$name" ] && echo "-DWIFI_BOOT -DRECHK_FRAMES=60")" > "$D/build.log" 2>&1 || { tail "$D/build.log"; exit 1; }
	cp "$D/b/Veranda Wi-Fi.cvt" "$D/fs/AUTOSTART.cvt"
	cp "$KERNEL/VERANDA.PRG" "$KERNEL/VERANDA.SYS" "$D/fs/"
	port=$((20000 + RANDOM % 20000))
	# start-up runs: bootup = the modem saved Pringles and is connected; bootdown = saved but not up yet (ATC);
	# bootnone = nothing saved, Pringles in WIFI.LST (the program scans and joins it by itself, then saves it)
	fopt=
	case $name in
		bootup) fopt=--joined ;;
		bootdown) fopt=--saved-down ;;
		bootnone) printf 'Pringles|crunchy123\r\n' > "$D/fs/VERANDA/.SYSTEM/WIFI.LST" ;;
	esac
	python3 -u "$REPO/tools/wifi/fakezim.py" --port $port $fopt --log "$D/fakezim.log" > "$D/fakezim.out" 2>&1 &
	fpid=$!
	sleep 0.5
	(cd "$D/fs" && exec "$EMU" -rom "$ROM" -prg VERANDA.PRG -run -echo -sound none -dump V \
		-uartclock 14.7456 -uart 9FE0 tcp:127.0.0.1:$port > "$D/console.txt" 2>&1) &
	epid=$!
	# (the subshell execs the emulator: epid is the emulator's PID)
	# (SIGTERM, not SIGINT: a background job ignores SIGINT; SDL turns either into a quit, which writes the dump)
	for i in $(seq 1 120); do
		sleep 0.5
		grep -q "WIFI TEST DONE\|WIFI TEST STOPPED" "$D/console.txt" && break
		kill -0 $epid 2>/dev/null || break
	done
	sleep 1.5
	kill -TERM $epid 2>/dev/null || true
	for i in 1 2 3 4 5 6 7 8 9 10; do kill -0 $epid 2>/dev/null || break; sleep 0.3; done
	kill -KILL $epid 2>/dev/null || true
	kill $fpid 2>/dev/null || true
	wait $epid 2>/dev/null || true
	wait $fpid 2>/dev/null || true
	dump=$(ls -t "$D/fs"/dump*.bin 2>/dev/null | head -1)
	if [ -n "$dump" ]; then
		python3 -I -B "$SDK/tools/vram2png.py" --color "$dump" "$SHOTS/wifi-$name.png" >/dev/null && echo "smoke: $name: screenshot $SHOTS/wifi-$name.png"
	else
		echo "smoke: $name: no dump"
	fi
	echo "smoke: $name: $(grep -c . "$D/console.txt") console lines"
	grep -a "WIFI\|Joined\|Could not\|networks\|Saved" "$D/console.txt" | sed 's/^/    /' | head -30
	grep -a "SAVED\|JOIN\|RECONN" "$D/fakezim.log" | sed 's/^[0-9.]* /    fake: /'
	case $name in
		bootup)
			grep -q "WIFI BOOT JOINED Pringles 192.168.4.77" "$D/console.txt" || { echo "smoke: FAIL $name: a card already joined was not noticed"; fail=1; }
			grep -q "RECONNECTED\|SAVED" "$D/fakezim.log" && { echo "smoke: FAIL $name: it changed a modem that was fine"; fail=1; } ;;
		bootdown)
			grep -q "WIFI BOOT JOINED Pringles 192.168.4.77" "$D/console.txt" || { echo "smoke: FAIL $name: the saved network was not brought up"; fail=1; }
			grep -q "RECONNECTED 'Pringles' (ATC)" "$D/fakezim.log" || { echo "smoke: FAIL $name: no ATC"; fail=1; } ;;
		bootnone)
			grep -q "WIFI BOOT JOINED Pringles 192.168.4.77" "$D/console.txt" || { echo "smoke: FAIL $name: the known network was not joined"; fail=1; }
			grep -q "SAVED ssid='Pringles' baud=115200" "$D/fakezim.log" || { echo "smoke: FAIL $name: the join was not saved by itself"; fail=1; } ;;
	esac
	if [ "$stop" = 99 ]; then
		grep -q "WIFI TEST DONE" "$D/console.txt" || { echo "smoke: FAIL $name: no WIFI TEST DONE"; fail=1; }
		grep -q "WIFI JOINED 192.168.4.77" "$D/console.txt" || { echo "smoke: FAIL $name: the hidden network was not joined"; fail=1; }
		grep -q "WIFI BAD REFUSED" "$D/console.txt" || { echo "smoke: FAIL $name: a wrong password was taken"; fail=1; }
		grep -q "SAVED ssid='Pringles' baud=115200" "$D/fakezim.log" || { echo "smoke: FAIL $name: not saved at 115200"; fail=1; }
		grep -q "WIFI KNOWN 1" "$D/console.txt" || { echo "smoke: FAIL $name: WIFI.LST"; fail=1; }
		grep -q "WIFI SERIAL LOST 0 OVERRUNS 0" "$D/console.txt" || { echo "smoke: FAIL $name: serial bytes lost"; fail=1; }
		[ "$(grep -c "3 networks found" "$D/console.txt")" = 2 ] || { echo "smoke: FAIL $name: a scan did not list all 3 networks"; fail=1; }
	fi
done
[ $fail = 0 ] && echo "smoke: PASS" || { echo "smoke: FAIL"; exit 1; }
