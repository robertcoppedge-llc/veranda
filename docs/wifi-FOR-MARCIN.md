# The wifi branch: a note for Marcin

This branch is Robert Coppedge's addition to Veranda 1.0.8. It was written with AI assistance: Robert directs the work and an AI agent writes the code and the documents. It is offered **for review only**. You are free to take any part of it, rewrite it by hand, or ignore all of it. Nothing here is a pull request, and nothing will be opened against veranda-x16/veranda.

## What is on the branch

- `apps/wifi/`: "Veranda Wi-Fi", a separate program in its own folder (scan with `ATW`, join with `ATW"SSID,PASSWORD"`, a typed name for hidden networks, known networks in `/VERANDA/.SYSTEM/WIFI.LST`, status from `ATI`/`ATI2`, save with `AT&W`). Made from the SDK's `template/c` with `tools/newapp.py`; files derived from your code keep your MIT notice.
- `tools/wifi/`: our build wrapper (runs your `tools/mkdist.sh` unchanged in WSL, then adds the program and runs `tools/mkmanifest.py` again), a 1.0.8 reproduction check, and a Python fake of Zimodem's Wi-Fi commands for testing in your emulator fork's `-uart ... tcp:` back-end.
- `docs/wifi-phase2-plan.md`, this note, `.gitattributes` (LF; CRLF only for .cmd/.bat/.sln; it changes no existing file) and `.vscode/tasks.json`.
- **Board-tested 2026-12-12: join works on the real card (Robert joined Wi-Fi with Veranda Wi-Fi on his X16, and Veranda Web then reached the internet). Scan, hidden names, save in the modem and the known list: not reported on the board yet.**
- Also tested against the fake modem in the emulator (`tools/wifi/smoke.sh`: scan, a wrong password refused, a hidden network typed and joined, `AT&W` at 115200, status, the known list). The scan listing needed `ser_fast = 1` (as vrnet sets) to keep every byte of a scan's burst.
- `WIFI.LST` keeps each known network's password in plain text on the SD card (Zimodem keeps the saved one in its flash the same way).
- **No upstream file is changed.** If you wanted the program in the package, the change on your side would be one `app apps/wifi "$V/APPS/Internet" "Veranda Wi-Fi.cvt=Veranda Wi-Fi.cvt"` line in `tools/mkdist.sh`.

## Notes on things found upstream (separate, each optional)

1. **`apps/console/con.cfg` and `con.h`.** `con` is a reserved device name on Windows, so `git clone` on Windows stops with "invalid path" and leaves no working tree. Renaming them (for example `cons.cfg`, `cons.h`) would let Windows users clone. This branch keeps both files unchanged in its commits; the Windows working copy only skips them with a sparse checkout.
2. **Windows quoting in the apps' Makefiles.** With cc65 on Windows, `cl65` drops the inner quotes of `-DVR_BUILD='"$(BUILD)"'` and `-DVR_RELEASE='"..."'` when it starts `cc65`, so About this X16 fails with "Invalid suffix .8 on floating constant". Building under Linux or WSL works. Not a bug in Veranda as such; a note for anyone building on Windows.
3. **`tools/vpack.py` writes the current time into each `.cvt` header** (bytes 23-27, `datetime.now()`). Two builds of the same tag therefore differ in those bytes and in the CRCs in `UPDATE.LST`. Honouring `SOURCE_DATE_EPOCH` (or `VERANDA_DATE`) there would make releases reproducible. Everything else reproduced byte for byte: the kernel files and 55 of the 57 package files we could build matched the 1.0.8 zip once those bytes were ignored.
4. **Veranda Web's no-modem message** (`apps/web/ptext.c`) tells the user "Check its Wi-Fi (Term: AT+CONFIG)". If a Wi-Fi program were part of Veranda, that text could point to it instead. Zimodem's `AT+CONFIG` menu also lists at most 20 networks and cannot join a hidden one, which is why the program uses `ATW` directly.

Thank you for Veranda.

## Phase 3: Veranda Dev (apps/dev) and x16push (AI-assisted, offered for review only)
A small Internet app that listens through Zimodem's server mode while it is open, takes files from one laptop (address plus token), checks their CRC-32 on the card and can run a PRG beside Veranda and come back. Its modem driver follows the approach of apps/term/tcp.c, and the run follows shell/prg.c (ToBASIC with TOBASIC_KEEP, the EXEC script below MEMTOP, RBOOT), both your MIT code, credited in its source. It patches no upstream file; tools/wifi/build.sh adds it to the package. Emulator-tested (tools/wifi/devsmoke.sh, fake modem); the listener is not board-tested yet. Nothing here is a request to merge.

