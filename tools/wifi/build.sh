#!/bin/bash
# Build the Veranda package on Linux (here: WSL Ubuntu on the dev laptop), from the
# committed state of this repository, into build/wsl-dist inside the repository.
#
#   tools/wifi/build.sh [REF]          REF: a branch, tag or commit; default WORKTREE: HEAD plus
#                                      the modified and new files of the working tree
#
# Environment:
#   VERANDA_VERSION the version (default: the VERSION file)
#   VERANDA_BUILD   the build id written into UPDATE.LST, README, About (default: the
#                   REF's short hash, as upstream's mkdist does)
#   VERANDA_DATE    the build date (default: today)
#   OUTNAME         the output folder under build/ (default wsl-dist): the SD-card package
#                   (VERANDA/, DOCUMENTS/, PC/ ...) and kernel/ with the four kernel files
#   CI_TOOLS        where tools/ci/setup.sh put cc65 (default $HOME/ci-tools)
#   VENV            a Python venv with Pillow (default $HOME/venv-veranda)
#
# Why Linux: upstream is built with cc65 547d923 on Linux; cl65 on Windows loses the
# quotes of -DVR_BUILD='"..."', and the tree has apps/console/con.h, which Windows
# cannot hold as a file name. The build runs in a scratch clone in the WSL home, so
# nothing builds on /mnt/d and the working tree is never touched.
# First time only: tools/ci/setup.sh cc65, and a venv with Pillow (tools/wifi/README.md).
set -e
REPO=$(cd "$(dirname "$0")/../.." && pwd)
REF=${1:-WORKTREE}
CI_TOOLS=${CI_TOOLS:-$HOME/ci-tools}
VENV=${VENV:-$HOME/venv-veranda}
OUTNAME=${OUTNAME:-wsl-dist}
# a clean PATH: under WSL the Windows PATH is appended, and its cl65.exe/python3 must not be found
export PATH="$VENV/bin:$CI_TOOLS/cc65/bin:/usr/local/bin:/usr/bin:/bin"
export CC65_HOME="$CI_TOOLS/cc65"
[ -x "$CI_TOOLS/cc65/bin/cl65" ] || { echo "build: no cc65 in $CI_TOOLS (run tools/ci/setup.sh cc65)" >&2; exit 1; }
[ -x "$VENV/bin/python3" ] || { echo "build: no Python venv with Pillow at $VENV" >&2; exit 1; }
SCRATCH=$HOME/veranda-build
rm -rf "$SCRATCH"
git clone -q --no-hardlinks "$REPO" "$SCRATCH"
cd "$SCRATCH"
if [ "$REF" = WORKTREE ]; then
	git checkout -q "$(git -C "$REPO" rev-parse 'HEAD^{commit}')"
	# the working tree's changes on top (never touches the working tree itself)
	git -C "$REPO" ls-files -z -m -o --exclude-standard > "$HOME/.veranda-wt.lst"
	[ ! -s "$HOME/.veranda-wt.lst" ] || { tar -C "$REPO" --null -T "$HOME/.veranda-wt.lst" -cf - | tar -C "$SCRATCH" -xf -; echo "build: with $(tr -cd '\0' < "$HOME/.veranda-wt.lst" | wc -c) changed or new files from the working tree"; }
else
	git checkout -q "$(git -C "$REPO" rev-parse "$REF^{commit}")"
fi
export VERANDA_BUILD=${VERANDA_BUILD:-$(git rev-parse --short HEAD)}
export VERANDA_DATE=${VERANDA_DATE:-$(date +%Y-%m-%d)}
echo "build: $(cc65 --version 2>&1), ref $(git rev-parse --short HEAD), build id $VERANDA_BUILD, date $VERANDA_DATE"
make -s all
make -s api
# the package as the release makes it (no optional siblings: mkdist warns for each; SHOP split as in
# tools/ci/build.sh), the work files apart from it
MKDIST_WORK="$SCRATCH/work" MKDIST_SHOP=${MKDIST_SHOP:-split} tools/mkdist.sh "$SCRATCH/pkg" > "$SCRATCH/mkdist.log" 2>&1 || { tail -30 "$SCRATCH/mkdist.log"; exit 1; }
grep '^mkdist: ' "$SCRATCH/mkdist.log" | sed 's/^/  /'
# (wifi) our programs, not in upstream's mkdist.sh: built against the SDK mkdist made,
# put into the package, then UPDATE.LST written again so Veranda Update knows them
if [ -d apps/wifi ]; then        # (not in a build of an upstream tag)
	W="$SCRATCH/work/b/wifi"
	mkdir -p "$W"
	make -s -C apps/wifi all SDK="$SCRATCH/work/sdk" OUT="$W" > "$W/build.log" 2>&1 || { tail -30 "$W/build.log"; exit 1; }
	cp "$W/Veranda Wi-Fi.cvt" "$SCRATCH/pkg/VERANDA/APPS/Internet/Veranda Wi-Fi.cvt"
	if [ -d apps/dev ]; then     # Veranda Dev (phase 3: the laptop pushes builds to the X16)
		W2="$SCRATCH/work/b/dev"
		mkdir -p "$W2"
		make -s -C apps/dev all SDK="$SCRATCH/work/sdk" OUT="$W2" > "$W2/build.log" 2>&1 || { tail -30 "$W2/build.log"; exit 1; }
		cp "$W2/Veranda Dev.cvt" "$SCRATCH/pkg/VERANDA/APPS/Internet/Veranda Dev.cvt"
		echo "  build: Veranda Dev.cvt ($(stat -c %s "$W2/Veranda Dev.cvt") bytes) in VERANDA/APPS/Internet"
	fi
	python3 -I -B tools/mkmanifest.py "$SCRATCH/pkg" --build "$VERANDA_BUILD" --date "$VERANDA_DATE" 	--version "${VERANDA_VERSION:-$(cat VERSION)}" --note "$(git log -1 --format=%s | cut -c1-300)" > /dev/null
	echo "  build: Veranda Wi-Fi.cvt ($(stat -c %s "$W/Veranda Wi-Fi.cvt") bytes) in VERANDA/APPS/Internet; UPDATE.LST: $(grep -c '^file ' "$SCRATCH/pkg/VERANDA/UPDATE.LST") files"
fi
OUT="$REPO/build/$OUTNAME"
rm -rf "$OUT"
mkdir -p "$OUT/kernel"
cp -r "$SCRATCH/pkg/." "$OUT/"
cp build/VERANDA.PRG build/VERANDA.SYS build/RBOOT build/RESCUE "$OUT/kernel/"
echo "build: package in build/$OUTNAME ($(find "$OUT" -type f | wc -l) files)"
