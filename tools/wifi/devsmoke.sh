#!/bin/bash
# Veranda Dev's smoke test (phase 3): the laptop pushes a small PRG to Veranda Dev in the modem-capable
# x16emu (the fake Zimodem's server side: tools/wifi/fakezim.py), BASIC runs it, Veranda and Veranda Dev
# come back (START.REQ), and the PRG's RESULT.TXT comes back to the laptop (tools/wifi/x16push.py).
#
#   tools/wifi/devsmoke.sh           two runs: "listening" (a screenshot of the window) and "push"
#
# The push run also checks that a wrong token and an oversized PRG are refused, and that a
# stale paired address is kept on a wrong token and dropped when the token matches. Screenshots (the
# emulator's VRAM dump at the end of each run) go to D:\Vintage\tools\veranda\smoke\shots\.
# Only the PIDs this script starts are stopped. Needs tools/wifi/build.sh first (build/wsl-dist).
set -u
REPO=$(cd "$(dirname "$0")/../.." && pwd)
EMU=${EMU:-$HOME/ci-tools/x16modem/x16emu}
ROM=${ROM:-$HOME/ci-tools/x16/rom.bin}
SDK=${SDK:-$REPO/build/sdk}
PKG=${PKG:-$REPO/build/wsl-dist}
SHOTS=${SHOTS:-$REPO/build/dev-smoke/shots}
export PATH="$HOME/venv-veranda/bin:$HOME/ci-tools/cc65/bin:/usr/local/bin:/usr/bin:/bin"
export CC65_HOME=$HOME/ci-tools/cc65 LD_LIBRARY_PATH=$HOME/sdl2/lib SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy
[ -f "$PKG/VERANDA/SHELL.cvt" ] || { echo "devsmoke: run tools/wifi/build.sh first" >&2; exit 1; }
mkdir -p "$SHOTS"
fail=0
TOKEN=SMOKE7
for run in listening:1 push:99; do
	name=$(echo $run | cut -d: -f1); stop=$(echo $run | cut -d: -f2)
	D=$REPO/build/dev-smoke/$name
	rm -rf "$D"; mkdir -p "$D/b" "$D/fs"
	make -s -C "$REPO/apps/dev" all SDK="$SDK" OUT="$D/b" CFLAGS="-DDEV_TEST -DDEV_STOP=$stop" > "$D/build.log" 2>&1 || { tail "$D/build.log"; exit 1; }
	cl65 -t cx16 -O -o "$D/VDTEST.PRG" "$REPO/tools/wifi/testprg/vdtest.c" || exit 1
	python3 -c "import sys; open(sys.argv[1], 'wb').write(b'\x01\x08' + bytes(40000))" "$D/BIG.PRG"
	cp -r "$PKG/VERANDA" "$D/fs/"
	cp "$PKG/VERANDA/VERANDA.PRG" "$PKG/VERANDA/VERANDA.SYS" "$D/fs/"
	cp "$D/b/Veranda Dev.cvt" "$D/fs/VERANDA/APPS/Internet/Veranda Dev.cvt"
	cp "$D/b/Veranda Dev.cvt" "$D/fs/AUTOSTART.cvt"
	mkdir -p "$D/fs/VERANDA/.SYSTEM"
	# a stale paired address: the right token must drop it; a wrong token must not
	printf 'laptop=192.168.4.50\ntoken=%s\nport=6464\npoll=0\nlast=\n' $TOKEN > "$D/fs/VERANDA/.SYSTEM/DEV.CFG"
	port=$((20000 + RANDOM % 10000)); lport=$((30000 + RANDOM % 10000))
	python3 -u "$REPO/tools/wifi/fakezim.py" --port $port --listen-port $lport --joined --log "$D/fakezim.log" > "$D/fakezim.out" 2>&1 &
	fpid=$!
	sleep 0.5
	(cd "$D/fs" && exec "$EMU" -rom "$ROM" -prg VERANDA.PRG -run -echo -sound none -dump V \
		-uartclock 14.7456 -uart 9FE0 tcp:127.0.0.1:$port > "$D/console.txt" 2>&1) &
	epid=$!
	for i in $(seq 1 120); do
		sleep 0.5
		grep -qa "VDEV LISTENING" "$D/console.txt" && break
		kill -0 $epid 2>/dev/null || break
	done
	if [ "$name" = push ]; then
		sleep 2
		P="python3 -u $REPO/tools/wifi/x16push.py 127.0.0.1 --port $lport --out $D/results"
		HOME=$D $P "$D/VDTEST.PRG" --token WRONG1 > "$D/push-wrongtoken.txt" 2>&1; rc1=$?
		sleep 1
		grep -q 'laptop=192.168.4.50' "$D/fs/VERANDA/.SYSTEM/DEV.CFG" || { echo "devsmoke: FAIL a wrong token changed the paired address"; fail=1; }
		HOME=$D $P "$D/BIG.PRG" --token $TOKEN --no-size-check > "$D/push-big.txt" 2>&1; rc2=$?
		sleep 1
		grep -q 'laptop=127.0.0.1' "$D/fs/VERANDA/.SYSTEM/DEV.CFG" || { echo "devsmoke: FAIL the paired address was not dropped for the token"; fail=1; }
		grep -qa "Paired address dropped" "$D/console.txt" || { echo "devsmoke: FAIL no log that the paired address was dropped"; fail=1; }
		sleep 1
		HOME=$D $P "$D/BIG.PRG" --token $TOKEN > "$D/push-big-local.txt" 2>&1; rc3=$?
		# finding the X16 (no host), and the address kept; a stale kept address is found again
		PY="python3 -u $REPO/tools/wifi/x16push.py --port $lport --subnet 127.0.0"
		export X16PUSH_CFG=$D/x16push.json
		$PY --find > "$D/find1.txt" 2>&1; rcf1=$?
		sleep 1
		$PY --find > "$D/find2.txt" 2>&1; rcf2=$?
		sleep 1
		echo '{"host": "127.0.0.9"}' > "$X16PUSH_CFG"
		$PY --find > "$D/find3.txt" 2>&1; rcf3=$?
		sleep 1
		# installing .cvt files: new, replaced, a wrong CRC-32 (the old one stays), refused places
		mkdir -p "$D/cvt"; printf 'FIRST-VERSION-OF-THE-TEST-APP-0123456789' > "$D/cvt/Test App.cvt"
		$PY --token $TOKEN --install "$D/cvt/Test App.cvt" > "$D/inst1.txt" 2>&1; rci1=$?
		sleep 1
		head -c 3000 /dev/urandom > "$D/cvt/Test App.cvt"; cp "$D/cvt/Test App.cvt" "$D/second.cvt"
		$PY --install "$D/cvt/Test App.cvt" > "$D/inst2.txt" 2>&1; rci2=$?
		sleep 1
		head -c 2000 /dev/urandom > "$D/cvt/Test App.cvt"
		$PY --install "$D/cvt/Test App.cvt" --bad-crc > "$D/inst3.txt" 2>&1; rci3=$?
		sleep 1
		$PY --install "$D/cvt/Test App.cvt" --to VERANDA/.SYSTEM > "$D/inst4.txt" 2>&1; rci4=$?
		sleep 1
		$PY --install "$D/cvt/Test App.cvt" --to VERANDA/../ETC > "$D/inst5.txt" 2>&1; rci5=$?
		sleep 1
		for f in find1 find2 find3 inst1 inst2 inst3 inst4 inst5; do sed "s/^/    $f: /" "$D/$f.txt"; done
		IDIR=$D/fs/VERANDA/APPS/Internet
		[ $rcf1 = 0 ] && grep -qx 127.0.0.1 "$D/find1.txt" || { echo "devsmoke: FAIL the X16 was not found"; fail=1; }
		[ $rcf2 = 0 ] && [ "$(tail -1 "$D/find2.txt")" = 127.0.0.1 ] || { echo "devsmoke: FAIL the kept address"; fail=1; }
		[ $rcf3 = 0 ] && grep -q "127.0.0.1" "$D/find3.txt" && grep -q '"host": "127.0.0.1"' "$X16PUSH_CFG" || { echo "devsmoke: FAIL a stale address was not found again"; fail=1; }
		[ $rci1 = 0 ] && [ $rci2 = 0 ] && cmp -s "$IDIR/Test App.cvt" "$D/second.cvt" || { echo "devsmoke: FAIL install: the file is not the second version ($rci1 $rci2)"; fail=1; }
		[ $rci3 = 2 ] && grep -q "crc" "$D/inst3.txt" && cmp -s "$IDIR/Test App.cvt" "$D/second.cvt" || { echo "devsmoke: FAIL a wrong CRC-32 was not refused with the old file kept ($rci3)"; fail=1; }
		[ $rci4 = 2 ] && [ $rci5 = 2 ] || { echo "devsmoke: FAIL install into .SYSTEM or .. was not refused ($rci4 $rci5)"; fail=1; }
		ls "$IDIR" | grep -q 'DEVIN\|BAK' && { echo "devsmoke: FAIL a temporary file was left: $(ls "$IDIR" | grep 'DEVIN\|BAK')"; fail=1; }
		# installing Veranda Dev itself, and RESTART: the desktop opens the new copy
		$PY --install "$D/b/Veranda Dev.cvt" > "$D/inst-self.txt" 2>&1; rcs=$?
		sleep 1
		$PY --restart > "$D/restart.txt" 2>&1; rcr=$?
		sleep 1
		for f in inst-self restart; do sed "s/^/    $f: /" "$D/$f.txt"; done
		[ $rcs = 0 ] && grep -q "opened again" "$D/inst-self.txt" && grep -q "sub=1" "$D/inst-self.txt" || { echo "devsmoke: FAIL installing Veranda Dev did not open the new one ($rcs)"; fail=1; }
		[ $rcr = 0 ] && grep -q "opened again" "$D/restart.txt" && grep -q "sub=1" "$D/restart.txt" && grep -q "q=1" "$D/restart.txt" || { echo "devsmoke: FAIL RESTART did not open Veranda Dev again ($rcr)"; fail=1; }
		[ "$(grep -ac 'VDEV RESTART' "$D/console.txt")" -ge 2 ] || { echo "devsmoke: FAIL the desktop was not asked to open Veranda Dev again"; fail=1; }
		# a second connection waits, then is taken when the first says BYE
		python3 - "$lport" "$TOKEN" > "$D/queue.txt" 2>&1 <<'PY' || { echo "devsmoke: FAIL the second connection was not queued"; fail=1; }
import socket, sys, time
port, token = int(sys.argv[1]), sys.argv[2]
def line(s):
    b = b''
    while b'\n' not in b:
        d = s.recv(256)
        if not d:
            break
        b += d
    return b.split(b'\n', 1)[0]
s1 = socket.create_connection(('127.0.0.1', port), 8)
s1.settimeout(8)
g1 = line(s1)
if not g1.startswith(b'VDEV1') or b'q=1' not in g1:
    sys.exit('no q=1 greeting: %r' % g1)
s1.sendall(('AUTH %s\n' % token).encode())
if line(s1) != b'OK':
    sys.exit('no auth')
s2 = socket.create_connection(('127.0.0.1', port), 8)
s2.settimeout(8)
b2 = line(s2)
if b2 != b'BUSY 1 1':
    sys.exit('queued client got %r' % b2)
s1.sendall(b'SESS LIST\n')
rows = [line(s1), line(s1), line(s1)]
if not rows[0].startswith(b'S 0 active ') or rows[1] != b'S 1 queued ' + rows[1].split()[3] + b' - 0 - wait' or rows[2] != b'END':
    sys.exit('SESS LIST %r' % rows)
s3 = socket.create_connection(('127.0.0.1', port), 8)
s3.settimeout(8)
if line(s3) != b'BUSY 2 2':
    sys.exit('second queued client was not BUSY 2 2')
s4 = socket.create_connection(('127.0.0.1', port), 8)
s4.settimeout(8)
if line(s4) != b'BUSY 0 2':
    sys.exit('full queue did not say BUSY 0 2')
s4.close()
s1.sendall(b'DROP 2\n')
drop2 = line(s1)
if drop2 != b'OK dropped 2':
    sys.exit('DROP 2 failed: %r' % drop2)
s3.close()
s1.sendall(b'DROP 9\n')
if line(s1) != b'ERR no such slot':
    sys.exit('DROP 9 was not refused')
s1.sendall(b'DROP\n')
if line(s1) != b'ERR DROP <slot>|SELF':
    sys.exit('DROP without an argument was not refused')
s2.close()
time.sleep(0.4)
s1.sendall(b'SESS LIST\n')
rows = [line(s1)]
while rows[-1] != b'END':
    rows.append(line(s1))
if any(r.startswith(b'S 1 queued') for r in rows):
    sys.exit('NO CARRIER did not prune the queued client: %r' % rows)
s1.sendall(b'DROP SELF\n')
if line(s1) != b'OK bye':
    sys.exit('DROP SELF failed')
s1.close()
print('q=1 queue, SESS LIST, DROP, BUSY 0 2')
PY
		sed "s/^/    queue: /" "$D/queue.txt"
		$PY --shot "$D/screen.vram" > "$D/shot.txt" 2>&1; rcshot=$?
		sed "s/^/    shot: /" "$D/shot.txt"
		[ $rcshot = 0 ] && [ "$(wc -c < "$D/screen.vram")" -eq 131072 ] || { echo "devsmoke: FAIL the screen was not saved ($rcshot)"; fail=1; }
		unset X16PUSH_CFG
		HOME=$D $P "$D/VDTEST.PRG" --token $TOKEN --run --fetch-result --timeout 150 > "$D/push.txt" 2>&1; rc4=$?
		for f in push-wrongtoken push-big push-big-local push; do sed "s/^/    $f: /" "$D/$f.txt"; done
		[ $rc1 = 2 ] || { echo "devsmoke: FAIL wrong token not refused ($rc1)"; fail=1; }
		[ $rc2 = 2 ] && grep -q "too big" "$D/push-big.txt" || { echo "devsmoke: FAIL the X16 took a 40002-byte PRG ($rc2)"; fail=1; }
		[ $rc3 = 2 ] || { echo "devsmoke: FAIL x16push sent a 40002-byte PRG ($rc3)"; fail=1; }
		[ $rc4 = 0 ] && grep -q "VDEV TEST PRG RAN OK" "$D/results/VDTEST/RESULT.TXT" 2>/dev/null || { echo "devsmoke: FAIL no RESULT.TXT back ($rc4)"; fail=1; }
	fi
	for i in $(seq 1 60); do
		grep -qa "VDEV TEST DONE\|VDEV TEST STOPPED" "$D/console.txt" && break
		kill -0 $epid 2>/dev/null || break
		sleep 0.5
	done
	sleep 1
	kill -TERM $epid 2>/dev/null || true
	for i in 1 2 3 4 5 6 7 8 9 10; do kill -0 $epid 2>/dev/null || break; sleep 0.3; done
	kill -KILL $epid 2>/dev/null || true
	kill $fpid 2>/dev/null || true
	wait $epid 2>/dev/null; wait $fpid 2>/dev/null
	dump=$(ls -t "$D/fs"/dump*.bin 2>/dev/null | head -1)
	if [ -n "$dump" ]; then
		python3 -I -B "$SDK/tools/vram2png.py" --color "$dump" "$SHOTS/dev-$name.png" >/dev/null && echo "devsmoke: $name: screenshot $SHOTS/dev-$name.png"
	else
		echo "devsmoke: $name: no dump"
	fi
	grep -a "VDEV\|VERANDA DEV\|SHELL START.REQ" "$D/console.txt" | sed 's/^/    console: /' | head -40
	grep -a "ACCEPT\|LISTEN\|HANGUP\|PEER" "$D/fakezim.log" | sed 's/^[0-9.]* /    fake: /' | head -20
	if [ "$stop" = 1 ]; then grep -qa "VDEV TEST STOPPED" "$D/console.txt" || { echo "devsmoke: FAIL $name: not listening"; fail=1; }; fi
	if [ "$stop" = 99 ]; then
		[ "$(grep -ac 'VERANDA DEV RUNNING' "$D/console.txt")" -ge 2 ] || { echo "devsmoke: FAIL Veranda Dev did not come back after the program"; fail=1; }
		grep -qa "VDEV TEST DONE" "$D/console.txt" || { echo "devsmoke: FAIL no VDEV TEST DONE"; fail=1; }
	fi
done
[ $fail = 0 ] && echo "devsmoke: PASS" || { echo "devsmoke: FAIL"; exit 1; }
