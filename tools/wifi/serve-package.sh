#!/bin/bash
# The package Veranda Update pulls from the laptop (branch wifi): the 1.0.8 release the card has, byte for
# byte, plus the Veranda Wi-Fi and Veranda Dev programs built from this branch, in build/wifi-serve (tools/wifi/mkserve.py
# says why it is not simply the package build.sh makes, and checks that nothing is dropped).
#
#   tools/wifi/serve-package.sh [--no-build] [--selftest] [--zip FILE]
#
#   --no-build   take the program from the last build (build/wsl-dist) instead of building again
#   --selftest   then serve the folder on a free local port for a moment, fetch UPDATE.LST and files the
#                way Veranda Update does, check their CRC-32, and stop the server (nothing is left running)
#   --zip FILE   the release (default D:\Vintage\tools\veranda\1.0.8\veranda-1.0.8-sdcard.zip)
# The server itself is started from Windows by tools/wifi/serve-wifi.cmd (a server in WSL is not on the LAN).
set -e
REPO=$(cd "$(dirname "$0")/../.." && pwd)
ZIP=/mnt/d/Vintage/tools/veranda/1.0.8/veranda-1.0.8-sdcard.zip
BUILD=1 SELF=0
while [ $# -gt 0 ]; do
	case $1 in
		--no-build) BUILD=0 ;;
		--selftest) SELF=1 ;;
		--zip) ZIP=$2; shift ;;
		*) echo "serve-package: unknown $1" >&2; exit 2 ;;
	esac
	shift
done
[ -f "$ZIP" ] || { echo "serve-package: no release zip $ZIP" >&2; exit 1; }
cd "$REPO"
[ $BUILD = 0 ] || bash tools/wifi/build.sh
CVT="$REPO/build/wsl-dist/VERANDA/APPS/Internet/Veranda Wi-Fi.cvt"
CVT2="$REPO/build/wsl-dist/VERANDA/APPS/Internet/Veranda Dev.cvt"
[ -f "$CVT" ] || { echo "serve-package: no $CVT (build first)" >&2; exit 1; }
[ -f "$CVT2" ] || { echo "serve-package: no $CVT2 (build first)" >&2; exit 1; }
ID=wifi-$(git rev-parse --short=7 HEAD)
[ -z "$(git status --porcelain -- apps/wifi apps/dev)" ] || ID=$ID'x'      # (the program has changes not committed)
python3 -I -B tools/wifi/mkserve.py --zip "$ZIP" --cvt "$CVT" --cvt "$CVT2" --out "$REPO/build/wifi-serve" --build "$ID"
if [ $SELF = 1 ]; then
	python3 -I -B - "$REPO/build/wifi-serve" <<'PY'
import subprocess, sys, time, urllib.request, zlib, re, os
pkg = sys.argv[1]
srv = os.path.join(pkg, 'PC', 'update_server.py')
ready = os.path.join(pkg, '..', 'wifi-serve.ready')
if os.path.exists(ready):
    os.remove(ready)
p = subprocess.Popen([sys.executable, srv, pkg, '--port', '0', '--bind', '127.0.0.1', '--ready', ready],
                     stderr=subprocess.DEVNULL)
try:
    for _ in range(50):
        if os.path.exists(ready) and open(ready).read().strip():
            break
        time.sleep(0.1)
    port = int(open(ready).read())
    get = lambda n: urllib.request.urlopen('http://127.0.0.1:%d/%s' % (port, n), timeout=10).read()
    lst = get('UPDATE.LST').decode('latin-1')
    n = bad = 0
    for l in lst.split('\n'):
        if l.startswith('file ') and not l.split(' ', 6)[3] == 'doc-sample':
            f = l.split(' ', 6)
            d = get(f[5])
            n += 1
            if len(d) != int(f[1]) or '%08x' % (zlib.crc32(d) & 0xFFFFFFFF) != f[2]:
                bad += 1
                print('selftest: BAD ' + f[6])
    assert re.search(r'^file \d+ [0-9a-f]{8} app - \S+ VERANDA/APPS/Internet/Veranda Wi-Fi\.cvt$', lst, re.M), 'no Wi-Fi line'
    print('selftest: UPDATE.LST and %d files fetched over HTTP: %s' % (n, 'PASS' if not bad else 'FAIL'))
    sys.exit(1 if bad else 0)
finally:
    p.terminate()
    p.wait()
    if os.path.exists(ready):
        os.remove(ready)
PY
fi
