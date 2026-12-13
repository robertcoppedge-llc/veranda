#!/bin/bash
# Veranda Dev's LIST, FETCH and big-file smoke test: x16push lists and fetches files in the modem-capable
# x16emu (fake Zimodem: tools/wifi/fakezim.py): any folder of the card, exact sizes, spaces in names, a folder
# fetched whole, every file compared with the emulator's host card ($D/fs); malformed and escaping paths are
# refused (ERR) without the session ending; and two big files (114,590 and 150,000 bytes: the TETRADS
# INGAME1/INGAME2 case) in one session, then a new session's greeting and one more push.
#
#   tools/wifi/listsmoke.sh              all
#   ONLY=twobig tools/wifi/listsmoke.sh  one part (twobig, listget)
#   APP=<dir of an apps/dev> PKG=<a build/wsl-dist>   another Dev (the one before this work), another package
#
# Only the PIDs this script starts are stopped. Needs tools/wifi/build.sh first (build/wsl-dist).
set -u
REPO=$(cd "$(dirname "$0")/../.." && pwd)
EMU=$HOME/ci-tools/x16modem/x16emu
ROM=/mnt/d/Vintage/tools/x16emu/linux-x86_64-r49/rom.bin
SDK=$HOME/veranda-build/work/sdk
PKG=${PKG:-$REPO/build/wsl-dist}
APP=${APP:-$REPO/apps/dev}
ONLY=${ONLY:-all}
export PATH="$HOME/venv-veranda/bin:$HOME/ci-tools/cc65/bin:/usr/local/bin:/usr/bin:/bin"
export CC65_HOME=$HOME/ci-tools/cc65 LD_LIBRARY_PATH=$HOME/sdl2/lib SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy
[ -f "$PKG/VERANDA/SHELL.cvt" ] || { echo "listsmoke: no package in $PKG (run tools/wifi/build.sh first)" >&2; exit 1; }
fail=0
bad() { echo "listsmoke: FAIL $*"; fail=1; }
TOKEN=SMOKE7
X16=$REPO/tools/wifi/x16push.py
D=${LSDIR:-$REPO/build/list-smoke}
rm -rf "$D"; mkdir -p "$D/b" "$D/fs" "$D/in"
make -s -C "$APP" all SDK="$SDK" OUT="$D/b" CFLAGS="-DDEV_TEST -DDEV_STOP=99" > "$D/build.log" 2>&1 || { tail "$D/build.log"; exit 1; }
ls -l "$D/b/Veranda Dev.cvt" | awk '{print "listsmoke: Dev " $5 " bytes"}'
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
stop() {
	kill -TERM $E 2>/dev/null || true
	for i in 1 2 3 4 5 6 7 8 9 10; do kill -0 $E 2>/dev/null || break; sleep 0.3; done
	kill -KILL $E 2>/dev/null || true
	kill $F 2>/dev/null || true
	wait $E 2>/dev/null; wait $F 2>/dev/null
	grep -a "VDEV CSTACK" "$D/console.txt" | sort -u | sed 's/^/    console: /'
}
X() { HOME=$D python3 -u $X16 127.0.0.1 --port $lport --token $TOKEN "$@"; }
want() { [ "$1" = 0 ] || bad "$2 (rc=$1)"; }
export LPORT=$lport

if [ $ONLY = all ] || [ $ONLY = twobig ]; then
	echo "listsmoke: == two big files in one session =="
	mkdir -p "$D/in/TETRADS"
	head -c 114590 /dev/urandom > "$D/in/TETRADS/INGAME1.ZSM"
	head -c 150000 /dev/urandom > "$D/in/TETRADS/INGAME2.ZSM"
	printf 'tail' > "$D/in/TETRADS/TAIL.DAT"
	s0=$(date +%s)
	X "$D/in/TETRADS" > "$D/big.txt" 2>&1; rc=$?
	echo "    two big files: rc=$rc, $(( $(date +%s) - s0 )) s"; sed 's/^/    big: /' "$D/big.txt" | tail -5
	want $rc "the two big files in one session"
	for f in INGAME1.ZSM INGAME2.ZSM TAIL.DAT; do cmp -s "$D/in/TETRADS/$f" "$D/fs/DEV/TETRADS/$f" || bad "$f differs on the card"; done
	sleep 2
	python3 - $lport $TOKEN "$REPO/tools/wifi" <<'PY' || bad "no greeting or no AUTH after the big files"
import sys
sys.path.insert(0, sys.argv[3])
import x16push
k, h = x16push.connect('127.0.0.1', int(sys.argv[1]), sys.argv[2], quiet=True)
print('    greeting after the big files:', h)
k.send('BYE'); k.close()
PY
	sleep 1
	printf 'after' > "$D/in/AFTER.DAT"
	X "$D/in/AFTER.DAT" --project TETRADS > "$D/after.txt" 2>&1; want $? "a push after the big files"
	[ "$(cat "$D/fs/DEV/TETRADS/AFTER.DAT" 2>/dev/null)" = after ] || bad "AFTER.DAT not on the card"
fi

if [ $ONLY = all ] || [ $ONLY = listget ]; then
	echo "listsmoke: == LIST and FETCH =="
	T=$D/in/ROCKRUN; mkdir -p "$T/CAVES" "$T/HISCORES" "$T/DEEP/A/B"
	python3 - "$T" <<'PY'
import os, random, sys
t = sys.argv[1]; r = random.Random(7)
def w(p, n): open(os.path.join(t, p), 'wb').write(bytes(r.randrange(256) for _ in range(n)))
w('LEVEL1.DAT', 1500)
for i in range(20): w('CAVES/CAVE%02d.BD' % i, r.randrange(300, 3000))
w('CAVES/EMPTY.BD', 0); w('CAVES/ONE.BD', 1); w('CAVES/K1.BD', 1024); w('CAVES/K2.BD', 2048); w('CAVES/K3.BD', 1025)
w('HISCORES/SCORES.DAT', 200); w('DEEP/A/B/C.DAT', 777)
PY
	X "$T" > "$D/p1.txt" 2>&1; want $? "the push of the test tree"
	head -c 114590 /dev/urandom > "$D/in/INGAME1.ZSM"
	X "$D/in/INGAME1.ZSM" --project ROCKRUN/BIG > "$D/p2.txt" 2>&1; want $? "the big file"
	sleep 1
	# lists: any folder of the card, sizes exact (the host card is the truth); a relative path is below /DEV
	python3 - "$D" "$REPO" <<'PY' || bad "a list differs from the card"
import os, re, subprocess, sys, time
D, REPO = sys.argv[1:3]
def lst(path):
    time.sleep(1)
    out = subprocess.run([sys.executable, '-u', REPO + '/tools/wifi/x16push.py', '127.0.0.1', '--port', os.environ['LPORT'], '--token', 'SMOKE7', '--list', path],
                         capture_output=True, text=True, env=dict(os.environ, HOME=D)).stdout
    r = []
    for l in out.splitlines():
        m = re.match(r'^([d-]) +(\d*)  (.+)$', l)
        if m:
            r.append((m.group(1), int(m.group(2) or 0), m.group(3).rstrip('/').upper()))
    return sorted(r)
def card(path):
    p = D + '/fs' + path
    return sorted((('d' if os.path.isdir(p + '/' + n) else '-'), 0 if os.path.isdir(p + '/' + n) else os.path.getsize(p + '/' + n), n.upper()) for n in os.listdir(p) if not n.startswith('.'))
bad = 0
for path in ['/', '/DEV', '/DEV/ROCKRUN', '/DEV/ROCKRUN/CAVES', '/VERANDA/APPS/Internet', '/DEV/ROCKRUN/DEEP/A/B']:
    got, exp = lst(path), card(path)
    ok = got == exp
    print('    list %-28s %3d entries %s' % (path, len(got), 'ok' if ok else 'DIFFERENT'))
    if not ok:
        bad += 1
        print('       got', got[:6]); print('       exp', exp[:6])
rel, ab = lst('ROCKRUN'), lst('/DEV/ROCKRUN')
print('    relative ROCKRUN = /DEV/ROCKRUN:', rel == ab and len(rel) > 0)
bad += not (rel == ab and rel)
sys.exit(1 if bad else 0)
PY
	R=$D/out; mkdir -p "$R"
	X --get /DEV/ROCKRUN/CAVES/CAVE00.BD "$R/c0.bd" > "$D/g1.txt" 2>&1; want $? "fetch a file"; cmp -s "$R/c0.bd" "$T/CAVES/CAVE00.BD" || bad "CAVE00.BD differs"
	for f in EMPTY ONE K1 K2 K3; do sleep 1; X --get /DEV/ROCKRUN/CAVES/$f.BD "$R/$f.bd" > "$D/g2.txt" 2>&1; want $? "fetch $f"; cmp -s "$R/$f.bd" "$T/CAVES/$f.BD" || bad "$f.BD differs"; done
	sleep 1; X --get ROCKRUN/LEVEL1.DAT "$R/l1.dat" > "$D/g3.txt" 2>&1; want $? "a path below /DEV"; cmp -s "$R/l1.dat" "$T/LEVEL1.DAT" || bad "LEVEL1.DAT differs"
	sleep 1; X --get "/VERANDA/APPS/Internet/Veranda Dev.cvt" "$R/dev.cvt" > "$D/g4.txt" 2>&1; want $? "a name with a space outside /DEV"; cmp -s "$R/dev.cvt" "$D/fs/VERANDA/APPS/Internet/Veranda Dev.cvt" || bad "Veranda Dev.cvt differs"
	sleep 1; X --get /AUTOSTART.cvt "$R/auto.cvt" > "$D/g4b.txt" 2>&1; want $? "a file in the card's root"; cmp -s "$R/auto.cvt" "$D/fs/AUTOSTART.cvt" || bad "AUTOSTART.cvt differs"
	s0=$(date +%s); sleep 1; X --get /DEV/ROCKRUN/BIG/INGAME1.ZSM "$R/big.zsm" > "$D/g5.txt" 2>&1; want $? "fetch the 114,590 byte file"
	echo "    big fetch: $(( $(date +%s) - s0 )) s"; tail -1 "$D/g5.txt" | sed 's/^/    /'
	cmp -s "$R/big.zsm" "$D/in/INGAME1.ZSM" || bad "the big file differs"
	sleep 1; X -r --get /DEV/ROCKRUN "$R/tree" > "$D/g6.txt" 2>&1; want $? "fetch a folder"; tail -1 "$D/g6.txt" | sed 's/^/    /'
	python3 - "$R/tree" "$D/fs/DEV/ROCKRUN" <<'PY' || bad "the fetched folder differs from the card"
import os, sys
def files(r):
    return {os.path.relpath(os.path.join(a, f), r).replace(os.sep, '/').upper(): open(os.path.join(a, f), 'rb').read() for a, d, n in os.walk(r) for f in n}
a, b = files(sys.argv[1]), files(sys.argv[2])
print('    folder: %d files fetched, %d on the card, equal: %s' % (len(a), len(b), a == b))
sys.exit(0 if a == b and a else 1)
PY
	# paths that must be refused; the session goes on
	before=$(cd "$D/fs" && find . | sort | md5sum)
	python3 - $lport $TOKEN "$REPO/tools/wifi" > "$D/raw.txt" 2>&1 <<'PY'
import sys
sys.path.insert(0, sys.argv[3])
import x16push
k, h = x16push.connect('127.0.0.1', int(sys.argv[1]), sys.argv[2], quiet=True)
print('greeting:', h)
assert h.get('del') == '1', 'no del=1 in the greeting'
cases = ['LIST /NOPE', 'LIST ..', 'LIST /DEV/..', 'LIST /DEV/../VERANDA', 'LIST //', 'LIST /DEV/', 'LIST /A:B', 'LIST /A*', 'LIST /DEV/?', 'LIST /DEV/.',
         'LIST /.', 'LIST /DEV/ROCKRUN/../..', 'LIST \\DEV', 'LIST', 'LIST   ', 'LIST NOPE', 'LIST a/../b', 'LIST /DEV/A=B', 'LIST /DEV/A,B', 'LIST /DEV/$', 'LIST ...',
         'FETCH /DEV/ROCKRUN', 'FETCH /', 'FETCH /DEV/NOPE.BIN', 'FETCH ..', 'FETCH /DEV/ROCKRUN/..', 'FETCH /VERANDA/../DEV/x', 'FETCH /DEV/ROCKRUN/LEVEL1.DAT/',
         'FETCH', 'FETCH /DEV/ROCKRUN/*', 'FETCH /DEV/ROCKRUN/LEVEL?.DAT', 'FETCH /DEV/ROCKRUN/@0:X',
         'DEL /', 'DEL /DEV', 'RMDIR /DEV', 'RMDIR /', 'RMDIR /dev', 'DEL ..', 'DEL /DEV/../AUTOSTART.cvt', 'RMDIR /VERANDA', 'DEL /DEV/ROCKRUN', 'DEL /dev', 'DEL /VERANDA',
         'DEL /DEV/ROCKRUN/NOPE.DAT', 'RMDIR /DEV/ROCKRUN/CAVES/CAVE00.BD', 'RMDIR /DEV/NOPE', 'DEL', 'RMDIR', 'DEL /DEV/ROCKRUN/*', 'DEL /DEV/ROCKRUN/@0:LEVEL1.DAT']
bad = 0
for c in cases:
    k.send(c)
    r = k.line()
    ok = r.startswith('ERR')
    bad += not ok
    print('%-4s %-34s -> %s' % ('ok' if ok else 'BAD', c, r))
k.send('LIST /DEV/ROCKRUN/HISCORES')
r = [k.line() for _ in range(2)]
good = r[0].startswith('F ') and r[1] == 'END'
print('%-4s the session goes on: %s' % ('ok' if good else 'BAD', r))
bad += not good
k.send('BYE'); k.close()
sys.exit(bad)
PY
	rc=$?; sed 's/^/    raw: /' "$D/raw.txt" | head -50
	[ $rc = 0 ] || bad "$rc paths were not refused, or the session did not go on"
	[ "$(cd "$D/fs" && find . | sort | md5sum)" = "$before" ] || bad "a refused path changed the card"
	# DEL and RMDIR: a pushed file goes, a folder with files stays, an empty folder goes, and nothing outside /DEV is touched
	printf 'gone' > "$D/in/DEL1.DAT"; sleep 1; X "$D/in/DEL1.DAT" --project ROCKRUN > "$D/p8.txt" 2>&1; want $? "a push to delete"
	[ -f "$D/fs/DEV/ROCKRUN/DEL1.DAT" ] || bad "DEL1.DAT not pushed"
	sleep 1; X --del /DEV/ROCKRUN/DEL1.DAT > "$D/d1.txt" 2>&1; want $? "DEL a file"; cat "$D/d1.txt" | sed 's/^/    /'
	[ ! -e "$D/fs/DEV/ROCKRUN/DEL1.DAT" ] || bad "DEL1.DAT is still on the card"
	sleep 1; X --del /DEV/ROCKRUN/DEL1.DAT > "$D/d2.txt" 2>&1; [ $? = 1 ] || bad "DEL of a missing file did not fail"; sed 's/^/    /' "$D/d2.txt"
	n0=$(ls "$D/fs/DEV/ROCKRUN/CAVES" | wc -l)
	sleep 1; X --rmdir /DEV/ROCKRUN/CAVES > "$D/d3.txt" 2>&1; [ $? = 1 ] || bad "RMDIR of a folder with files did not fail"; sed 's/^/    /' "$D/d3.txt"
	[ "$(ls "$D/fs/DEV/ROCKRUN/CAVES" | wc -l)" = "$n0" ] || bad "RMDIR emptied or changed a folder with files"
	mkdir -p "$D/fs/DEV/ROCKRUN/EMPTYDIR"
	sleep 1; X --rmdir /DEV/ROCKRUN/EMPTYDIR > "$D/d4.txt" 2>&1; want $? "RMDIR an empty folder"; sed 's/^/    /' "$D/d4.txt"
	[ ! -e "$D/fs/DEV/ROCKRUN/EMPTYDIR" ] || bad "EMPTYDIR is still on the card"
	mkdir -p "$D/fs/DEV/ROCKRUN/EMPTY2"; printf 'x' > "$D/in/DEL2.DAT"; sleep 1; X "$D/in/DEL2.DAT" --project ROCKRUN > "$D/p7.txt" 2>&1
	sleep 1; X --del ROCKRUN/DEL2.DAT --rmdir ROCKRUN/EMPTY2 > "$D/d5.txt" 2>&1; want $? "DEL and RMDIR in one run (relative paths below /DEV)"
	[ ! -e "$D/fs/DEV/ROCKRUN/DEL2.DAT" ] && [ ! -e "$D/fs/DEV/ROCKRUN/EMPTY2" ] || bad "DEL2.DAT or EMPTY2 still on the card"
	cp "$D/fs/AUTOSTART.cvt" "$D/fs/ROOTDEL.TST"; mkdir -p "$D/fs/ROOTDIR"
	sleep 1; X --del /ROOTDEL.TST --rmdir /ROOTDIR > "$D/d6.txt" 2>&1; want $? "DEL and RMDIR outside /DEV (a file and a folder in the card's root)"; sed 's/^/    /' "$D/d6.txt"
	[ ! -e "$D/fs/ROOTDEL.TST" ] && [ ! -e "$D/fs/ROOTDIR" ] || bad "ROOTDEL.TST or ROOTDIR still on the card"
	[ -f "$D/fs/AUTOSTART.cvt" ] && [ -d "$D/fs/VERANDA" ] && [ -d "$D/fs/DEV" ] || bad "something outside /DEV went"
	sleep 1; printf 'again' > "$D/in/AGAIN.DAT"; X "$D/in/AGAIN.DAT" --project ROCKRUN > "$D/p9.txt" 2>&1; want $? "a push after the lists and fetches"
	[ "$(cat "$D/fs/DEV/ROCKRUN/AGAIN.DAT" 2>/dev/null)" = again ] || bad "AGAIN.DAT not on the card"
fi
stop
[ $fail = 0 ] && echo "listsmoke: PASS" || { echo "listsmoke: FAIL"; exit 1; }

