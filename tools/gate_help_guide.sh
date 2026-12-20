#!/bin/bash
# Smoke & visual verification for Veranda Help & About Veranda.
# Tests launching Help > Veranda Help and Help > About Veranda from the
# main menu bar in x16emu, captures screenshots of About, TOC, and paged
# graphical Help pages, and converts them to PNG.
set -e
cd "$(dirname "$0")/.."
OUT=${OUT:-build/gate/help_guide}
SHOTS=${SHOTS:-/workspace/veranda-help-shots}
PY="python3 -I -B"
EMU=${EMU:-$HOME/ci-tools/x16modem/x16emu}
ROM=${ROM:-$HOME/Projects/x16-rom/build/x16/rom.bin}
export CC65_HOME=${CC65_HOME:-$HOME/.local/share/cc65}
export PATH=$CC65_HOME/bin:$PATH

ok() { echo "ok    $*"; }
fail() { echo "FAIL  $*"; echo "GATE help_guide: FAIL"; exit 1; }

rm -rf "$OUT"
mkdir -p "$OUT" "$SHOTS"
SDK="$OUT/sdk"

$PY tools/mkguide.py --check || fail "mkguide.py --check"
$PY tools/mkguide.py "$OUT/GUIDE.VHP" || fail "mkguide.py"

make -s api all >/dev/null
tools/mksdk.sh "$SDK" >/dev/null || fail "mksdk"
mkdir -p "$OUT/shell" "$OUT/help"
cp shell/*.c shell/*.h shell/*.s shell/*.inc shell/Makefile shell/app.hdr shell/icon.pbm shell/icons3.txt shell/icons3s.txt "$OUT/shell/"
make -s -C "$OUT/shell" SDK="$(realpath "$SDK")" >"$OUT/shell/build.log" 2>&1 || { tail -20 "$OUT/shell/build.log"; fail "shell build"; }
make -s -C apps/help test SDK="$(realpath "$SDK")" OUT="$(realpath "$OUT/help")" >"$OUT/help/build.log" 2>&1 || { tail -20 "$OUT/help/build.log"; fail "help test build"; }
ok "built shell and Veranda Help test build"

# Run 1: Launch Help > Veranda Help from the shell main menu, step through About, TOC, and 4 pages
R="$OUT/run-help"
mkdir -p "$R/VERANDA/APPS/Tools" "$R/VERANDA/.SYSTEM" "$R/VERANDA/HELP" "$R/DOCUMENTS"
cp "$OUT/shell/SHELL.cvt" build/VERANDA.PRG "$R/VERANDA/"
cp build/VERANDA.SYS build/VERANDA.PRG "$R/"
cp "$OUT/help/Help.cvt" "$R/VERANDA/APPS/Tools/Veranda Help.cvt"
cp "$OUT/GUIDE.VHP" "$R/VERANDA/HELP/GUIDE.VHP"
echo "hello" > "$R/DOCUMENTS/Note.txt"

$PY - "$R/SHELL.TST" <<'EOF'
import sys
sys.path.insert(0, 'tests')
import shell_script as ss
p0 = ss.Part()
p0.wait(30)
p0.menu('help', 'help')
p0.wait(120)
p0.end(ss.END_STOP)
p1 = ss.Part()
p1.wait(30)
p1.end(ss.END_DONE)
ss.write(sys.argv[1], [p0, p1])
EOF

(cd "$R" && SDL_VIDEODRIVER=dummy timeout -s INT 60 "$EMU" -rom "$ROM" -prg VERANDA.PRG -run 	-warp -sound none -echo > console.txt 2>&1) || true
tr -d '\r' < "$R/console.txt" > "$R/console.log"

for tag in "HELP TEST START" "HELP SHOT ABOUT" "HELP SHOT TOC" "HELP SHOT DESKTOP" "HELP SHOT WRAP" "HELP SHOT DEV" "HELP SHOT KEYS" "HELP TEST DONE" "SHELL DONE"; do
	grep -q "$tag" "$R/console.log" || { tail -30 "$R/console.log"; fail "missing $tag"; }
done
ok "Help > Veranda Help launched, rendered About + TOC + 4 pages, returned to shell (SHELL DONE)"

# Convert BMPs to PNGs in $SHOTS
$PY - "$R" "$SHOTS" <<'EOF'
import os, sys
from PIL import Image
src, dst = sys.argv[1], sys.argv[2]
mapping = [
    ("HELP_ABOUT.BMP", "about.png"),
    ("HELP_TOC.BMP", "help-toc.png"),
    ("HELP_P0.BMP", "help-desktop.png"),
    ("HELP_WRAP.BMP", "help-wrap.png"),
    ("HELP_DEV.BMP", "help-dev.png"),
    ("HELP_KEYS.BMP", "help-keys.png"),
]
for b, p in mapping:
    bp = os.path.join(src, b)
    assert os.path.exists(bp), f"missing {bp}"
    im = Image.open(bp)
    im.save(os.path.join(dst, p))
    print(f"ok    saved {os.path.join(dst, p)} ({im.size[0]}x{im.size[1]})")
EOF

# Also capture a screenshot of the desktop with the Help menu open!
R2="$OUT/run-menu"
mkdir -p "$R2/VERANDA/APPS/Tools" "$R2/VERANDA/.SYSTEM" "$R2/VERANDA/HELP" "$R2/DOCUMENTS"
cp "$OUT/shell/SHELL.cvt" build/VERANDA.PRG "$R2/VERANDA/"
cp build/VERANDA.SYS build/VERANDA.PRG "$R2/"
cp "$OUT/help/Help.cvt" "$R2/VERANDA/APPS/Tools/Veranda Help.cvt"
cp "$OUT/GUIDE.VHP" "$R2/VERANDA/HELP/GUIDE.VHP"
$PY - "$R2/SHELL.TST" <<'EOF'
import sys
sys.path.insert(0, 'tests')
import shell_script as ss
p = ss.Part()
p.wait(30)
x = ss.MENU_X['help']
p.at(x, 7, 0, 4)
p.at(x, 7, 1, 8)
p.at(x, 24, 0, 12)
p.end(ss.END_DONE)
ss.write(sys.argv[1], [p])
EOF
(cd "$R2" && SDL_VIDEODRIVER=dummy timeout -s INT 45 "$EMU" -rom "$ROM" -prg VERANDA.PRG -run 	-warp -sound none -echo -dump V > console.txt 2>&1) || true
if [ -f "$R2/dump.bin" ]; then
	$PY tools/vram2png.py --color "$R2/dump.bin" "$SHOTS/desktop-help-menu.png" >/dev/null 2>&1 && ok "saved $SHOTS/desktop-help-menu.png"
fi

echo "GATE help_guide: PASS"
