# Building this branch (wifi)

This branch is a working copy of Veranda 1.0.8 (https://github.com/veranda-x16/veranda, MIT, Marcin Spoczynski) for the Wi-Fi work. The remote `upstream` has its push address set to `DISABLED`. Pushes go to robertcoppedge-llc/veranda.

## Why the build runs in WSL

- Upstream builds with cc65 at commit 547d923 on Linux. On Windows `cl65` loses the quotes of `-DVR_BUILD='"..."'` (the apps then fail with "Invalid suffix .8 on floating constant"), and the Makefiles need a POSIX shell.
- `apps/console/con.cfg` and `con.h` cannot be files on Windows (`con` is a device name). This copy uses `git config core.sparseCheckout true` with `.git/info/sparse-checkout` excluding those two, and `core.protectNTFS false` so Git accepts them in its index. The WSL build clones the repository again inside Linux, where they exist. If you re-clone on Windows: `git clone --no-checkout`, set those two config values and the sparse file, then `git checkout`.
- `core.autocrlf` is `false` in this clone, so files stay LF as upstream has them.

## One-time setup (done on DADS on 2026-12-12)

In WSL Ubuntu (no sudo needed):

    cd /mnt/d/Vintage/src/veranda-x16 && tools/ci/setup.sh cc65     # cc65 547d923 into ~/ci-tools/cc65 (about 15 s)
    python3 -m venv --without-pip ~/venv-veranda
    curl -fsSL -o /tmp/get-pip.py https://bootstrap.pypa.io/get-pip.py && ~/venv-veranda/bin/python /tmp/get-pip.py -q
    ~/venv-veranda/bin/pip install -q pillow                          # Veranda's icon and picture tools need it

## Build

- VS Code: Terminal > Run Build Task (Ctrl+Shift+B), "Veranda: build package (WSL)".
- Or: `tools\wifi\build-wifi.cmd [REF]`. Default REF is the working tree (HEAD plus modified and new files); a tag or commit builds that.
- Output: `build/wsl-dist/` is the SD-card package (`VERANDA/`, `DOCUMENTS/`, `PC/`, `SHOP/` for the optional programs) and `kernel/` with VERANDA.PRG, VERANDA.SYS, RBOOT, RESCUE. `build/` is ignored by Git.
- The package lacks the programs from Veranda's sibling repositories (Write, Calc, games, players); `mkdist` warns for each. They are not needed for the Wi-Fi work.
- Build id: the commit's short hash (override with `VERANDA_BUILD`). It goes into `UPDATE.LST`, so an update from this branch is told apart from a release.

## Does it reproduce the 1.0.8 release?

`tools\wifi\repro-check.cmd` builds tag v1.0.8 with the release's build id (b65716c) and date (2026-12-09) and compares it with `veranda-1.0.8-sdcard.zip` (`tools/wifi/compare.py`). Result on 2026-12-12: the kernel (VERANDA.PRG, VERANDA.SYS, RBOOT, RESCUE) is byte-identical; of 57 files the package shares with the release, 55 are identical once the 5-byte pack time that `tools/vpack.py` writes into every `.cvt` header is ignored (without ignoring it: 24 identical, 33 differ only in those bytes). `UPDATE.LST` and `SHOP.LST` differ because the optional programs from the sibling repositories are not built here and the pack time changes the CRCs. The release's Write, Calc, dictionaries and templates come from those siblings.

## Serving the package to the X16 (Veranda Update, "a PC on my network")

- VS Code task "Veranda Wi-Fi: build package and serve it to the X16 (port 8644)", or `tools\wifi\serve-wifi.cmd [--no-build]`. It builds in WSL, runs `tools/wifi/serve-package.sh` (the 1.0.8 release the card has, byte for byte, plus Veranda Wi-Fi; `mkserve.py` checks that nothing of the release is dropped), and serves `build/wifi-serve` with Windows Python (C:\Python314, which Windows Firewall already allows) until Ctrl+C.
- "Veranda Wi-Fi: make the package only and self-test it (WSL)": the same without the server staying up; it serves a spare local port for a moment, fetches every file, checks the CRC-32 and stops.
- The X16's steps, the address, the firewall and what Update does with extra apps: docs/wifi-phase3-notes.md.

## Veranda Dev and x16push (phase 3)
- x16push.py / x16push.cmd: push a build to Veranda Dev and run it (see docs/wifi-x16push-howto.md and docs/wifi-phase3-notes.md section 4).
- devsmoke.sh: the emulator smoke test (fake modem in server mode, testprg/vdtest.c), including the `q=1` queue (`BUSY`, `SESS LIST`, `DROP`); screenshots in `build/dev-smoke/shots` unless `SHOTS` is set.
- wraptest.py and q1test.py: host tests for `.PRG.WRAP` parsing and for x16push skipping leading `BUSY` lines.
- listsmoke.sh: the LIST, FETCH, DEL, RMDIR and two-big-files smoke test (docs/wifi-list-fetch.md, docs/wifi-phase3-notes.md section 6). APP=<dir> and PKG=<dir> pick another Dev and another package; LSDIR=<dir> puts its work (and the emulator card) elsewhere: a card on /mnt/d makes x16emu stall and lose UART bytes, use a Linux folder.
- iconsmoke.sh: the menu bar's Wi-Fi icon (joined, down, saved-but-down, no modem, hover and click, and a join that happens after the desktop is up). The kernel records where the icon sits and the shell draws it and asks the modem, so this one needs a package whose VERANDA.PRG and SHELL.cvt are from this tree.
