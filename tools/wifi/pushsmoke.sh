#!/bin/bash
# Veranda Dev's subfolder and big-file smoke test: x16push pushes a folder tree (subfolders, an empty
# file, a deep path) to Veranda Dev in the modem-capable x16emu (fake Zimodem: tools/wifi/fakezim.py),
# every file is compared on the emulator's host card ($D/fs/DEV/...), illegal paths are refused with
# nothing made outside /DEV/<project>/, and a 114,590 byte file (the TETRADS INGAME1.ZSM case that
# timed out) goes through with the card check's WAIT keepalives.
#
#   tools/wifi/pushsmoke.sh          the new Dev ("new") and then the Dev before subfolders ("old": a
#                                    folder push is refused before a byte is sent, a big flat file
#                                    still goes through the new x16push)
#
# Only the PIDs this script starts are stopped. Needs tools/wifi/build.sh first (build/wsl-dist).
set -u
REPO=$(cd "$(dirname "$0")/../.." && pwd)
EMU=$HOME/ci-tools/x16modem/x16emu
ROM=/mnt/d/Vintage/tools/x16emu/linux-x86_64-r49/rom.bin
SDK=$HOME/veranda-build/work/sdk
PKG=${PKG:-$REPO/build/wsl-dist}
OLDREF=${OLDREF:-HEAD}
export PATH="$HOME/venv-veranda/bin:$HOME/ci-tools/cc65/bin:/usr/local/bin:/usr/bin:/bin"
export CC65_HOME=$HOME/ci-tools/cc65 LD_LIBRARY_PATH=$HOME/sdl2/lib SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy
[ -f "$PKG/VERANDA/SHELL.cvt" ] || { echo "pushsmoke: run tools/wifi/build.sh first" >&2; exit 1; }
fail=0
bad() { echo "pushsmoke: FAIL $*"; fail=1; }
TOKEN=SMOKE7
X16=$REPO/tools/wifi/x16push.py

start() {	# start NAME APPDIR: the build, the card, the fake modem, the emulator (E=pid, F=pid, port in lport)
	name=$1; app=$2
	D=$REPO/build/push-smoke/$name
	rm -rf "$D"; mkdir -p "$D/b" "$D/fs"
	make -s -C "$app" all SDK="$SDK" OUT="$D/b" CFLAGS="-DDEV_TEST -DDEV_STOP=99" > "$D/build.log" 2>&1 || { tail "$D/build.log"; exit 1; }
	cp -r "$PKG/VERANDA" "$D/fs/"
	cp "$PKG/VERANDA/VERANDA.PRG" "$PKG/VERANDA/VERANDA.SYS" "$D/fs/"
	cp "$D/b/Veranda Dev.cvt" "$D/fs/VERANDA/APPS/Internet/Veranda Dev.cvt"
	cp "$D/b/Veranda Dev.cvt" "$D/fs/AUTOSTART.cvt"
	mkdir -p "$D/fs/VERANDA/.SYSTEM"
	printf 'laptop=127.0.0.1\ntoken=%s\nport=6464\npoll=0\nlast=\n' $TOKEN > "$D/fs/VERANDA/.SYSTEM/DEV.CFG"
	port=$((20000 + RANDOM % 10000)); lport=$((30000 + RANDOM % 10000))
	python3 -u "$REPO/tools/wifi/fakezim.py" --port $port --listen-port $lport --joined --log "$D/fakezim.log" > "$D/fakezim.out" 2>&1 &
	F=$!
	sleep 0.5
	(cd "$D/fs" && exec "$EMU" -rom "$ROM" -prg VERANDA.PRG -run -echo -sound none \
		-uartclock 14.7456 -uart 9FE0 tcp:127.0.0.1:$port > "$D/console.txt" 2>&1) &
	E=$!
	for i in $(seq 1 120); do
		sleep 0.5
		grep -qa "VDEV LISTENING" "$D/console.txt" && break
		kill -0 $E 2>/dev/null || break
	done
	sleep 2
}
stop() {
	kill -TERM $E 2>/dev/null || true
	for i in 1 2 3 4 5 6 7 8 9 10; do kill -0 $E 2>/dev/null || break; sleep 0.3; done
	kill -KILL $E 2>/dev/null || true
	kill $F 2>/dev/null || true
	wait $E 2>/dev/null; wait $F 2>/dev/null
	grep -a "VDEV CSTACK" "$D/console.txt" | sort -u | sed 's/^/    console: /'
}
push() { HOME=$D python3 -u $X16 127.0.0.1 --port $lport --token $TOKEN "$@"; }
tree() { (cd "$D/fs" && find . -type f -o -type d | sort); }
# compare SRC (a laptop folder) with the card's /DEV/<proj>/ : every file there, same bytes, nothing else
same() {
	python3 - "$1" "$D/fs/DEV/$2" <<'PY'
import os, sys
src, dst = sys.argv[1:]
def files(r):
    o = {}
    for root, d, n in os.walk(r):
        for f in n:
            p = os.path.join(root, f)
            o[os.path.relpath(p, r).replace(os.sep, '/').upper()] = open(p, 'rb').read()
    return o
a, b = files(src), files(dst) if os.path.isdir(dst) else {}
miss = sorted(set(a) - set(b)); extra = sorted(set(b) - set(a))
diff = sorted(k for k in a if k in b and a[k] != b[k])
print('    compared %d files: %d missing, %d extra, %d different' % (len(a), len(miss), len(extra), len(diff)), miss[:3], extra[:3], diff[:3])
sys.exit(1 if miss or extra or diff else 0)
PY
}

mktree() {
	T=$D/in/ROCKRUN; rm -rf "$D/in"; mkdir -p "$T/CAVES" "$T/HISCORES" "$T/DEEP/A/B" "$T/SUB"
	python3 - "$T" <<'PY'
import os, random, sys
t = sys.argv[1]; r = random.Random(7)
def w(p, n): open(os.path.join(t, p), 'wb').write(bytes(r.randrange(256) for _ in range(n)))
open(os.path.join(t, 'ROCKRUN.PRG'), 'wb').write(b'\x01\x08' + bytes(r.randrange(256) for _ in range(3000)))
w('LEVEL1.DAT', 1500)
for i in range(20): w('CAVES/CAVE%02d.BD' % i, r.randrange(300, 3000))
w('CAVES/EMPTY.BD', 0); w('CAVES/ONE.BD', 1); w('CAVES/K1.BD', 1024); w('CAVES/K2.BD', 2048)
w('HISCORES/SCORES.DAT', 200); w('HISCORES/NAMES.TXT', 90)
w('DEEP/A/B/C.DAT', 777)
open(os.path.join(t, 'SUB/OVERLAY.PRG'), 'wb').write(b'\x01\x08' + bytes(r.randrange(256) for _ in range(40000)))
PY
}

for mode in new old; do
	if [ $mode = new ]; then app=$REPO/apps/dev; else
		O=$REPO/build/push-smoke/oldsrc; rm -rf "$O"; mkdir -p "$O"
		(cd "$REPO" && git archive $OLDREF apps/dev) | tar -x -C "$O" || exit 1
		app=$O/apps/dev
	fi
	start $mode "$app"
	echo "pushsmoke: == $mode Dev =="
	head -3 "$D/console.txt" | head -0
	mktree
	if [ $mode = new ]; then
		push "$D/in/ROCKRUN" > "$D/p1.txt" 2>&1; rc=$?
		tail -4 "$D/p1.txt" | sed 's/^/    /'
		[ $rc = 0 ] || bad "folder push rc=$rc"
		same "$D/in/ROCKRUN" ROCKRUN || bad "folder tree differs on the card"
		grep -q "CAVES/CAVE00.BD -> /DEV/ROCKRUN/CAVES/CAVE00.BD" "$D/p1.txt" || bad "no path in the report"
		grep -q "sub=1" "$D/p1.txt" || bad "no sub=1 in the greeting"
		# --project with a subfolder
		printf 'hello' > "$D/in/H.DAT"
		sleep 1; push "$D/in/H.DAT" --project ROCKRUN/HISCORES > "$D/p2.txt" 2>&1 || bad "--project NAME/SUB push"
		[ "$(cat "$D/fs/DEV/ROCKRUN/HISCORES/H.DAT" 2>/dev/null)" = hello ] || bad "H.DAT not in /DEV/ROCKRUN/HISCORES"
		# a name the X16 would refuse: the whole push stops before anything is sent; then --skip-invalid
		mkdir -p "$D/in/BADTREE/SUB"; printf x > "$D/in/BADTREE/GOOD.DAT"; printf x > "$D/in/BADTREE/has space.dat"
		printf x > "$D/in/BADTREE/SUB/AVERYLONGNAME_0123456789.DAT"; printf y > "$D/in/BADTREE/SUB/OK.DAT"
		before=$(tree)
		sleep 1; push "$D/in/BADTREE" > "$D/p3.txt" 2>&1; rc=$?
		sed 's/^/    /' "$D/p3.txt"
		[ $rc = 2 ] && [ "$(tree)" = "$before" ] || bad "bad names: rc=$rc or the card changed"
		sleep 1; push "$D/in/BADTREE" --skip-invalid > "$D/p4.txt" 2>&1; rc=$?
		[ $rc = 0 ] && [ -f "$D/fs/DEV/BADTREE/GOOD.DAT" ] && [ -f "$D/fs/DEV/BADTREE/SUB/OK.DAT" ] && [ ! -e "$D/fs/DEV/BADTREE/SUB/AVERYLONGNAME_0123456789.DAT" ] || bad "--skip-invalid (rc=$rc)"
		# --project strict: the old behaviour made /DEV/ROCKRUNHISCORES
		before=$(tree)
		sleep 1; push "$D/in/H.DAT" --project 'A:B' > "$D/p5.txt" 2>&1; rc=$?
		[ $rc = 2 ] && [ "$(tree)" = "$before" ] || bad "--project A:B (rc=$rc)"
		sleep 1; push "$D/in/H.DAT" --project '../X' > "$D/p5.txt" 2>&1; rc=$?
		[ $rc = 2 ] && [ "$(tree)" = "$before" ] || bad "--project ../X (rc=$rc)"
		# raw protocol: every one of these must be answered ERR, and nothing may be made
		before=$(tree)
		python3 - $lport $TOKEN "$REPO/tools/wifi" > "$D/raw.txt" 2>&1 <<'PY'
import sys, time
sys.path.insert(0, sys.argv[3])
import x16push
port, token = int(sys.argv[1]), sys.argv[2]
cases = ['RAW ../X', 'RAW /ABS', 'RAW A//B', 'RAW A/.B', 'RAW A/B:C', 'RAW A\\B', 'RAW A/B/C/D/E', 'RAW A/ABCDEFGHIJKLMNOPQ',
         'RAW A/', 'RAW /', 'RAW ./X', 'RAW A/../X', 'RAW A/..', 'RAW A/B/..', 'RAW .', 'RAW ..', 'RAW/X Y', '../RAW Y', 'RAW* Y', 'RAW A/B*C', 'RAW a/b/c/d/e/f.dat']
bad = 0
for c in cases:
    k, h = x16push.connect('127.0.0.1', port, token, quiet=True)
    k.send('PUT %s 3 %08x' % (c, 0xdeadbeef))
    r = k.line()
    ok = r.startswith('ERR')
    bad += not ok
    print('%-4s %-28s -> %s' % ('ok' if ok else 'BAD', c, r))
    k.close(); time.sleep(1.2)
sys.exit(bad)
PY
		rc=$?; sed 's/^/    raw: /' "$D/raw.txt" | head -30
		[ $rc = 0 ] || bad "$rc illegal PUTs were not refused"
		[ "$(tree)" = "$before" ] || { bad "an illegal PUT changed the card"; diff <(echo "$before") <(tree) | head; }
	fi
	# the big file: TETRADS INGAME1.ZSM was 114,590 bytes
	head -c 114590 /dev/urandom > "$D/in/INGAME1.ZSM"
	sleep 1
	if [ $mode = old ]; then
		push "$D/in/ROCKRUN" > "$D/o1.txt" 2>&1; rc=$?
		sed 's/^/    old: /' "$D/o1.txt" | tail -3
		[ $rc = 2 ] && grep -q "cannot take subfolders" "$D/o1.txt" && [ ! -e "$D/fs/DEV" ] || bad "the old Dev was not refused cleanly (rc=$rc)"
		sleep 1
	fi
	s0=$(date +%s)
	push "$D/in/INGAME1.ZSM" --project TETRADS > "$D/big.txt" 2>&1; rc=$?
	s1=$(date +%s)
	tail -2 "$D/big.txt" | sed 's/^/    big: /'
	echo "    big file: rc=$rc, $((s1 - s0)) s"
	[ $rc = 0 ] && cmp -s "$D/in/INGAME1.ZSM" "$D/fs/DEV/TETRADS/INGAME1.ZSM" || bad "the 114,590 byte file ($mode, rc=$rc)"
	# (the next session: the card is fine afterwards)
	sleep 1
	printf 'after' > "$D/in/AFTER.DAT"
	push "$D/in/AFTER.DAT" --project TETRADS > "$D/after.txt" 2>&1 || bad "a push after the big file ($mode)"
	stop
done
[ $fail = 0 ] && echo "pushsmoke: PASS" || { echo "pushsmoke: FAIL"; exit 1; }
