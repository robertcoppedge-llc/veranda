#!/bin/bash
# The debug build of Veranda: the full SD-card package plus its debug symbols,
# into build/debug-dist inside the repository.
#
#   tools/build-debug.sh [REF]         REF: as for tools/wifi/build.sh (default WORKTREE:
#                                      HEAD plus the working tree's changes)
#   make debug                         the same, from the working tree
# From Windows (VS Code task "Veranda: debug build (WSL)"): tools\build-debug.cmd
#
# build/debug-dist/
#   VERANDA/  DOCUMENTS/  PC/  SHOP/  kernel/   the package, exactly as tools/wifi/build.sh
#                                              makes it into build/wsl-dist (same build id,
#                                              same bytes): nothing is added to the programs
#   debug-symbols/
#     kernel/     resident.{map,lab}, bank_<B>.{map,lab}, loader.{map,lab}, rboot.{map,lab}:
#                 ld65 map files and VICE label files (x16emu monitor: ll "file")
#     shell/      SHELL.cvt's map and labels, the resident part and its overlays
#     apps/<dir>/ each built-in application's map and labels (Veranda Help, About this X16,
#                 Veranda Wi-Fi, Veranda Dev, ...)
#     sdk/        veranda.lib's exports (the SDK's jump table and library routines)
#     SHA256SUMS  of the package's files, to tell which build is on a card
#   BUILD-INFO.txt   commit, branch, build id, date, tool versions, sizes of the key files
#
# The programs are not rebuilt with cc65 -g or other flags: the kernel core, the shell's
# resident part and several shell overlays have only a few bytes free, and the debug
# package must be the same code as the normal package, so a bug seen on the X16 is the
# same bug. The symbols come from the map files every link already writes (-m) and from
# the kernel's label files (-Ln); they cost no space on the X16.
set -e
REPO=$(cd "$(dirname "$0")/.." && pwd)
REF=${1:-WORKTREE}
SCRATCH=${VERANDA_BUILD_SCRATCH:-$HOME/veranda-build}     # tools/wifi/build.sh's scratch clone
OUT="$REPO/build/debug-dist"

OUTNAME=debug-dist bash "$REPO/tools/wifi/build.sh" "$REF"

[ -d "$SCRATCH/work/b" ] || { echo "debug: no build files in $SCRATCH/work/b" >&2; exit 1; }
SYM="$OUT/debug-symbols"
rm -rf "$SYM"
mkdir -p "$SYM/kernel" "$SYM/apps" "$SYM/sdk"
PY=python3

# the kernel: kbuild.py links with -m and -Ln already
cp "$SCRATCH"/build/k/*.map "$SCRATCH"/build/k/*.lab "$SYM/kernel/" 2>/dev/null || true
# the loader (VERANDA.PRG) and RBOOT: linked again from the same objects, only for their symbols
KINC="-I $SCRATCH/inc -I $SCRATCH/build/gen -I $SCRATCH/build/kgen -I $SCRATCH/kernel --bin-include-dir $SCRATCH/build/kgen"
( cd "$SCRATCH" && \
  ld65 -C cfg/loader.cfg -o /dev/null -m "$SYM/kernel/loader.map" -Ln "$SYM/kernel/loader.lab" build/k/loader.o build/k/ressyms.o && \
  ld65 -C cfg/rboot.cfg -o /dev/null -m "$SYM/kernel/rboot.map" -Ln "$SYM/kernel/rboot.lab" build/k/rboot.o ) \
  || echo "debug: note: no loader/rboot symbols"

# the shell and the applications: every .map the package build wrote under work/b
n=0
while IFS= read -r -d '' m; do
	rel=${m#"$SCRATCH/work/b/"}
	d="$SYM/apps/$(dirname "$rel")"
	[ "$(dirname "$rel")" != shell ] || d="$SYM/shell"
	mkdir -p "$d"
	cp "$m" "$d/"
	"$PY" "$REPO/tools/mklbl.py" "$m" "$d/$(basename "$m" .map).lbl" >/dev/null
	n=$((n + 1))
done < <(find "$SCRATCH/work/b" -name '*.map' -print0 | sort -z)
# label files some builds write themselves (VeraBASIC, the console)
while IFS= read -r -d '' l; do
	rel=${l#"$SCRATCH/work/b/"}
	d="$SYM/apps/$(dirname "$rel")"
	mkdir -p "$d"
	cp "$l" "$d/"
done < <(find "$SCRATCH/work/b" -name '*.lbl' -print0 | sort -z)

# the SDK library
if [ -f "$SCRATCH/work/sdk/lib/veranda.lib" ]; then
	cp "$SCRATCH/work/sdk/lib/veranda.lib" "$SYM/sdk/"
	od65 --dump-exports "$SCRATCH/work/sdk/lib/veranda.lib" > "$SYM/sdk/veranda.lib.exports.txt" 2>/dev/null || true
fi
( cd "$OUT" && find VERANDA DOCUMENTS PC SHOP kernel -type f -print0 | sort -z | xargs -0 sha256sum ) > "$SYM/SHA256SUMS"

# BUILD-INFO.txt
if [ "$REF" = WORKTREE ]; then COMMIT=$(git -C "$REPO" rev-parse 'HEAD^{commit}'); else COMMIT=$(git -C "$REPO" rev-parse "$REF^{commit}"); fi
BRANCH=$(git -C "$REPO" rev-parse --abbrev-ref HEAD)
DIRTY=$(git -C "$REPO" status --porcelain --untracked-files=normal | wc -l)
{
	echo "Veranda debug build"
	echo "built:      $(date '+%Y-%m-%d %H:%M:%S %z') on $(hostname)"
	echo "commit:     $COMMIT"
	echo "branch:     $BRANCH"
	echo "ref built:  $REF$([ "$DIRTY" -gt 0 ] && echo " (working tree had $DIRTY changed or new files)" || true)"
	echo "version:    ${VERANDA_VERSION:-$(cat "$REPO/VERSION")}"
	echo "build id:   $(grep -m1 -o 'build [^ ]*' "$OUT/VERANDA/UPDATE.LST" 2>/dev/null | cut -d' ' -f2 || true)"
	echo "cc65:       $(PATH="$HOME/ci-tools/cc65/bin:$PATH" cc65 --version 2>&1 | head -1)"
	echo "symbols:    $n map files from the shell and the applications, plus the kernel's"
	echo
	echo "Key files (bytes):"
	for f in VERANDA/VERANDA.PRG VERANDA/VERANDA.SYS VERANDA/SHELL.cvt "VERANDA/APPS/Tools/Veranda Help.cvt" \
	         VERANDA/HELP/GUIDE.VHP "VERANDA/APPS/Tools/About this X16.cvt" "VERANDA/APPS/Internet/Veranda Wi-Fi.cvt" \
	         "VERANDA/APPS/Internet/Veranda Dev.cvt" VERANDA/UPDATE.LST; do
		if [ -f "$OUT/$f" ]; then printf '  %8d  %s\n' "$(stat -c %s "$OUT/$f")" "$f"; else printf '  %8s  %s\n' missing "$f"; fi
	done
	echo
	echo "Package files: $(find "$OUT/VERANDA" "$OUT/DOCUMENTS" "$OUT/PC" "$OUT/SHOP" "$OUT/kernel" -type f | wc -l), symbol files: $(find "$SYM" -type f | wc -l)"
	echo
	echo "The programs are byte for byte the normal package (tools/wifi/build.sh): the debug"
	echo "build adds debug-symbols/ and this file, and changes no code."
	echo "To try it on the X16 without touching the card's installed Veranda, copy VERANDA/"
	echo "to a separate folder such as /DEV/VERANDADBG/VERANDA and start that VERANDA.PRG"
	echo "from BASIC; do not copy its AUTOBOOT.X16 over the card's top-level AUTOBOOT.X16."
} > "$OUT/BUILD-INFO.txt"
echo "debug: package and symbols in build/debug-dist ($(find "$OUT" -type f | wc -l) files)"
cat "$OUT/BUILD-INFO.txt"
