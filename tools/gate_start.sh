#!/bin/bash
# Gate start (DECISIONS V620-V629): the start screen, from VERANDA.PRG's
# text phase to the desktop.
#
#   tools/gate_start.sh        (OUT=... where the results go, default build/gate/start)
#
# 1. the kernel as released and two test kernels: SPL_STOP_LD (VERANDA.PRG
#    ends the emulator with a dump after 5 of VERANDA.SYS's banks, or after
#    an error's message) and SPL_STOP_K (the kernel ends it once its start
#    screen is drawn); the SDK; the shell, and two test shells (SPLSHOT:
#    the end at the bar's column 27, after the desk file, and at 32, the
#    bar full before the desktop is drawn)
# 2. the runs on the host folder, 512 KB, R49 (tests/check_start.py on
#    each dump):
#    - text: VERANDA.PRG's text phase mid-load: the text layer at scale 1,
#      Sunroom's sage and ink, "Veranda", the bar's frame, 3 columns
#    - kernel: the kernel's start screen at 640 x 480: 9 columns; the
#      same picture as the text phase but for the bar (the change from
#      text to bitmap does not show)
#    - mid, full: the shell's start: 28 (the loader's bar after the shell's
#      records 22 and 23, the .PRG.WRAP overlays; 27 before them), then 32 columns
#    - desk: the desktop after it (a script's end): the theme's palette,
#      splash 0, SHELL STARTED; its picture
#    - user (V626): a user's settings (another paper, the theme, a
#      picture) in the card's layout: every frame from the text phase to
#      the desktop the sage (or the desktop's own pixels), then the
#      desktop at once
#    - not found, another build: the loader's messages on the text screen
#      as it was (scale 1, BASIC's colours: tools/text2png.py)
# Screenshots: $OUT/text.png, kernel.png, mid.png, full.png, desk.png,
# user-last.png, user-first.png (the frames before and at the change),
# notfound.png, stamp.png
set -e
cd "$(dirname "$0")/.."
OUT=${OUT:-build/gate/start}
PY="python3 -I -B"
R49=${R49:-$HOME/Downloads/Release.R49.ROM.Image/rom.bin}
ROM=${ROM:-$R49}
EMU=${EMU:-$HOME/Projects/x16-emulator/build/x16emu}
export CC65_HOME=${CC65_HOME:-$HOME/.local/share/cc65}
export PATH=$CC65_HOME/bin:$PATH

ok() { echo "ok    $*"; }
fail() { echo "FAIL  $*"; exit 1; }

[ -f "$ROM" ] || fail "no ROM at $ROM"
[ -x "$EMU" ] || fail "no emulator at $EMU"
rm -rf "$OUT"
mkdir -p "$OUT"
OUT=$(cd "$OUT" && pwd)
TOP=$(pwd)
$PY tools/apigen.py api/veranda.api build/gen >/dev/null || fail "the API table"
SIZES=$($PY tools/kbuild.py) || fail "the kernel does not build"
echo "      ${SIZES#kbuild: }"
for t in LD K; do
	$PY tools/kbuild.py --out "${OUT#$TOP/}/k$t" -D SPL_STOP_$t >/dev/null || fail "the test kernel SPL_STOP_$t does not build"
done
tools/mksdk.sh "$OUT/sdk" >/dev/null || fail "the SDK does not install"
SDK=$(cd "$OUT/sdk" && pwd)
shell() {       # shell <folder> [defines]
	cp -r shell "$OUT/$1"
	rm -f "$OUT/$1"/*.cvt "$OUT/$1"/*.bin "$OUT/$1"/*.map "$OUT/$1"/*.o
	make -s -C "$OUT/$1" SDK="$SDK" DEFS="$2" >"$OUT/$1.log" 2>&1 || { cat "$OUT/$1.log"; fail "the shell ($1) does not build"; }
}
shell src
shell mid -DSPLSHOT=27
shell full -DSPLSHOT=32
ok "built: the kernel, the test kernels (SPL_STOP_LD, SPL_STOP_K), the shell, the test shells (SPLSHOT 27, 32)"

# prep <name> <kernel folder> <shell folder or ->: the host folder $D with
# VERANDA.PRG, VERANDA.SYS (and SHELL.cvt); run: and the emulator in it
prep() {
	D=$OUT/run/$1
	rm -rf "$D"
	mkdir -p "$D"
	cp "$2/VERANDA.PRG" "$2/VERANDA.SYS" "$D/"
	[ "$3" = - ] || cp "$OUT/$3/SHELL.cvt" "$D/"
}
emu() {         # emu <name>: the run in $D, a dump at the end
	(cd "$D" && SDL_VIDEODRIVER=dummy timeout -s INT 60 "$EMU" -rom "$ROM" -ram 512 -prg VERANDA.PRG -run \
		-warp -sound none -echo -dump RV > console.txt 2>&1) || true
	[ -f "$D/dump.bin" ] || { tr -d '\r' < "$D/console.txt" | tail -12; fail "$1: the run did not end with a dump"; }
}
run() {
	prep "$@"
	emu "$1"
}

# 2. the start screen
run text "$OUT/kLD" -
$PY tests/check_start.py text "$D/dump.bin" 3 "$OUT/text.png" || fail "text"
run kernel "$OUT/kK" -
$PY tests/check_start.py bitmap "$D/dump.bin" 9 "$OUT/kernel.png" || fail "kernel"
$PY tests/check_start.py same "$OUT/text.png" "$OUT/kernel.png" || fail "the text phase and the bitmap"
run mid build mid
$PY tests/check_start.py bitmap "$D/dump.bin" 28 "$OUT/mid.png" || fail "mid"
grep -a -q "SHELL STARTED" "$D/console.txt" || fail "mid: the shell did not start"
run full build full
$PY tests/check_start.py bitmap "$D/dump.bin" 32 "$OUT/full.png" || fail "full"

# the desktop after it (a script: a moment, then the end)
prep desk build src
$PY - "$D" <<'EOF' || fail "the desk run's script"
import os, sys
sys.path.insert(0, 'tests')
import shell_script as ss
p = ss.Part()
p.wait(30)
p.end(ss.END_DONE)
ss.write(os.path.join(sys.argv[1], 'SHELL.TST'), [p])
EOF
emu desk
grep -a -q "SHELL STARTED" "$D/console.txt" && grep -a -q "SHELL DONE" "$D/console.txt" || fail "desk: no SHELL STARTED, SHELL DONE"
$PY tests/check_start.py desk "$D/dump.bin" || fail "desk"
$PY tools/vram2png.py --color "$D/dump.bin" "$OUT/desk.png" >/dev/null || fail "desk: vram2png"
ok "the desktop after it: $OUT/desk.png"

# (V626) the colours through the start with a user's settings: Preferences'
# file (the paper $DDD and the ink $000, Sunroom with accent 3, desktop 14,
# highlight 5), the picture Sunroom Tiles named in WALLPAPER.CFG, the
# card's layout (the shell, the settings, the picture in /VERANDA); every
# frame recorded (-gif, at the X16's speed) from power on to the desktop
prep user build -
mkdir -p "$D/VERANDA/.SYSTEM" "$D/VERANDA/WALLPAPERS"
cp "$OUT/${USERSHELL:-src}/SHELL.cvt" "$D/VERANDA/"
$PY tools/wall_tiles.py "$D/VERANDA/WALLPAPERS/Sunroom Tiles.cvt" "$OUT/run/tiles" >/dev/null || fail "user: tools/wall_tiles.py"
$PY - "$D" <<'EOF' || fail "user: the settings and the script"
import os, sys
sys.path.insert(0, 'tests')
import shell_script as ss
d = sys.argv[1]
block = bytes([0xDD, 0x0D, 0x00, 0x00, 600 & 255, 600 >> 8, 0x14, 0xFF, 0xE0, 0x84, 3, 14, 5, 0x85, 0x80, 0xC7])
open(os.path.join(d, 'VERANDA', '.SYSTEM', 'Veranda Prefs.cvt'), 'wb').write(bytes(508) + block)
c = bytearray(64)
c[0:3] = b'WP\x01'
c[8:21] = b'Sunroom Tiles'
c[32:51] = b'/VERANDA/WALLPAPERS'
open(os.path.join(d, 'VERANDA', '.SYSTEM', 'WALLPAPER.CFG'), 'wb').write(bytes(c))
p = ss.Part()
p.wait(30)
p.end(ss.END_DONE)
ss.write(os.path.join(d, 'SHELL.TST'), [p])
EOF
(cd "$D" && SDL_VIDEODRIVER=dummy timeout -s INT 60 "$EMU" -rom "$ROM" -ram 512 -prg VERANDA.PRG -run \
	-sound none -echo -gif start.gif > console.txt 2>&1) || true
grep -a -q "SHELL DONE" "$D/console.txt" || { tr -d '\r' < "$D/console.txt" | tail -12; fail "user: no SHELL DONE"; }
grep -a -q "SHELL THEME 3 14 5" "$D/console.txt" || fail "user: not the settings' theme"
$PY tests/check_start.py frames "$D/start.gif" "$OUT/user" || fail "user"

# the loader's errors: the text screen as it was, the message
D=$OUT/run/notfound
rm -rf "$D"
mkdir -p "$D"
cp "$OUT/kLD/VERANDA.PRG" "$D/"
(cd "$D" && SDL_VIDEODRIVER=dummy timeout -s INT 30 "$EMU" -rom "$ROM" -ram 512 -prg VERANDA.PRG -run \
	-warp -sound none -echo -dump V > console.txt 2>&1) || true
[ -f "$D/dump.bin" ] || fail "not found: no dump"
$PY tools/text2png.py "$D/dump.bin" "$OUT/notfound.png" --want "VERANDA.SYS NOT FOUND" || fail "not found: the message"
$PY tests/check_start.py back "$D/dump.bin" || fail "not found"
ok "VERANDA.SYS not found: the message on the text screen as it was: $OUT/notfound.png"
D=$OUT/run/stamp
rm -rf "$D"
mkdir -p "$D"
cp "$OUT/kLD/VERANDA.PRG" "$D/"
cp "$OUT/kK/VERANDA.SYS" "$D/"
(cd "$D" && SDL_VIDEODRIVER=dummy timeout -s INT 30 "$EMU" -rom "$ROM" -ram 512 -prg VERANDA.PRG -run \
	-warp -sound none -echo -dump V > console.txt 2>&1) || true
[ -f "$D/dump.bin" ] || fail "another build: no dump"
$PY tools/text2png.py "$D/dump.bin" "$OUT/stamp.png" --want "VERANDA.PRG AND VERANDA.SYS ARE NOT OF ONE BUILD" \
	--want 'LOAD"RESCUE" AND RUN' || fail "another build: the message"
$PY tests/check_start.py back "$D/dump.bin" || fail "another build"
ok "VERANDA.SYS of another build: the message (RESCUE) on the text screen as it was: $OUT/stamp.png"
echo "pictures: $OUT/text.png $OUT/kernel.png $OUT/mid.png $OUT/full.png $OUT/desk.png $OUT/user-last.png $OUT/user-first.png $OUT/notfound.png $OUT/stamp.png"
echo "GATE start: PASS"
