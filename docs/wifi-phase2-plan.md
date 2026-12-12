> This branch (wifi) is Robert Coppedge's addition, written with AI assistance (Robert directs it, an AI agent writes the code). It is offered to Veranda's author for review only; he is free to take, rewrite by hand or ignore any of it. See docs/wifi-FOR-MARCIN.md.

# Veranda Wi-Fi, phase 2 plan

Written 2026-12-12 (Chicago time). Branch `wifi` of the local Veranda copy at `D:\Vintage\src\veranda-x16`, which starts from the v1.0.8 tag (commit b689686, build b65716c). Nothing here has been run on the board. What was read in source or docs is marked as read; guesses are marked as guesses.

Phase 1 (Veranda on the SD card) works, Robert tested it on 2026-12-12. Phase 3 (remote deploy and smoke tests from the laptop) is later and only touched in the last section.

## 1. What Veranda already has for networking (read in the 1.0.8 source)

Veranda already talks to a Zimodem Wi-Fi card. It does not set up the Wi-Fi.

| Piece | What it does | Where |
|---|---|---|
| Serial driver `vrser` | Polls the card's 16C550 UART from VERA's line interrupt into an 8 KB ring in a RAM bank. Finds the modem's baud rate itself (`AT` at 115200, 57600, 38400, 19200, 9600, then `ATB`). Finds the UART: the address saved in `/VERANDA/.SYSTEM/MODEM.CFG`, else `$9FE0`, else the first one at `$9F60-$9FF0`. | `sdk/lib/vrser.h`, `vrsync.c`, `vrprobe.s`, `docs/NET.md` |
| `vrnet` | TCP sockets (4 at once) through the modem's command mode with packets (`ATC"host:port"`, `ATCS` for TLS, `ATT`, XON per packet, CRC-8). Code after Packet16 (Marcin Spoczynski's FTP client; MIT, used with his permission, credited in the sources). Never waits: a step per main-loop pass. | `sdk/lib/vrnet.c`, `docs/NET.md` |
| About this X16 | Shows which UART is the modem, "Choose modem", "Ask the modem" (sends `AT` and `ATI` only, shows Zimodem's version line). | `apps/about/about.c` |
| Term | A terminal to the modem. This is where Wi-Fi is set today: type `AT+CONFIG` and use Zimodem's own menu. Also `ATI`, `ATI2`. | `apps/term`, `docs/manual/Network-setup.md` |
| Veranda Update | Fetches `UPDATE.LST` and the changed files from GitHub (TLS, `ATCS`) or from a PC (`PC/update_server.py`, plain TCP, port 8644, home network only). Checks size and CRC-32, replaces files together, keeps an undo copy, resumes. | `apps/update`, `tools/update_server.py` |
| Veranda Shop | Installs the optional programs one at a time from `SHOP.LST`, through the same update code. | `apps/shop` |
| FTP, Gopher, Gemini, Chat (IRC), Claude, Ask, Maps, Web, Radio | Network programs on `vrnet`. Radio reads `STATIONS.TXT` (internet radio stations) and wants the optional "Veranda Zimodem" firmware (`AT+VCHIP`); Maps and Web use `AT+VPIC` from the same firmware. | `apps/*` |

Answers to the questions you asked:

- **Scan Wi-Fi networks?** No. Nothing in Veranda sends `ATW`.
- **Join or save a network?** No. The docs say: "The Wi-Fi network is set in the modem, not in Veranda" and tell the user to type `AT+CONFIG` in Term. A search of the C, header, assembly, Python and shell sources for `ATW`, `AT+CONFIG`, `AT&W`, `SSID` and `AT+PING` found only Term's default status commands (`ATI;ATI2`) and two messages that send the user to "Term: AT+CONFIG" (Veranda Web's no-modem panel, `apps/web/ptext.c`).
- **Update itself over the network?** Yes (Veranda Update, from GitHub with TLS, or from a PC on the home network). It needs the modem already joined to a network.
- **Download apps?** Yes (Veranda Shop). Same condition.
- **Any settings or control panel for Wi-Fi?** No. Preferences has no network page. About this X16 only picks the UART.

So a Wi-Fi app is new ground and does not collide with anything upstream.

## 2. How the X16 talks to the card

Read in TexElec's product page, Veranda's `docs/NET.md` and the Zimodem README and source (zcommand.ino, zconfigmode.ino, zimodem.ino on the master branch):

- **Card:** TexElec "Commander X16 921.6Kbps Serial & ESP32 Network Card": an ESP32-WROOM-U with a 6 dBi external antenna and Zimodem preinstalled. Robert's card is probably this one; the 2026-12-11 research Page could not confirm it from the box. `ATI` on the board will say.
- **UART:** a 16C550 behind DIP switches, default IO7 low, `$9FE0-$9FEF`. Crystal 14.7456 MHz. Veranda polls it 8 times a frame at 57600 baud; 115200 overruns the 16-byte FIFO (NET.md). The card has no usable CTS.
- **Commands the app needs (Zimodem README and source):**

| Command | What it does | Detail from the source |
|---|---|---|
| `ATW` | Scan. One line per network: `SSID (RSSI)` and a `*` after it when encrypted. | One synchronous `WiFi.scanNetworks()` with the library's defaults: hidden networks are not listed, one pass, no channel or band in the output. |
| `ATWn` | Same, at most n lines. | |
| `ATW"SSID,PASSWORD"` | Join. `OK` or `ERROR`. | Blocks the modem until it joins or gives up after 20 half-seconds (10 s). A comma in the SSID breaks it (the first comma splits). `ATW"SSID,PW,IP,DNS,GW,MASK"` sets a fixed address. |
| `ATI` | Banner: Zimodem version, then `CONNECTED TO <ssid> (<ip>)`, `ERROR ON <ssid>` or `INITIALIZED`, then `READY.` | |
| `ATI2` | IP address (`0.0.0.0` when not joined). | |
| `ATI3` | The SSID stored in the modem (not a live status). | |
| `ATI6` | MAC address. | Useful for a router's allow list. |
| `AT&W` | Save the configuration: Wi-Fi name and password, **and the baud rate**, echo, flow control and others. | See "Open question: the saved baud rate" below. |
| `AT&L`, `ATZ` | Reload the saved configuration. | `ATZ` keeps the Wi-Fi connection and the baud rate. |
| `AT+PING"host"` | Checks Wi-Fi and DNS. | |
| `AT+CONFIG` | Zimodem's menu. Its Wi-Fi page lists **at most 20** scanned networks, only by number, then asks for the password. | A hidden or cut-off network cannot be chosen there. |

Only one Wi-Fi network is stored in the modem. A list of known networks has to be kept by Veranda (see the app below).

## 3. Why "Pringles" did not show (a diagnosis, not confirmed)

Cause candidates from the source and the ESP32's limits, most likely first. None of this was tried on the board.

1. **Pringles is on 5 GHz only.** The ESP32 radio is 2.4 GHz 802.11 b/g/n and cannot see 5 GHz. Many routers use one name for both bands (band steering) and show it to a 2.4 GHz device on 2.4 GHz anyway. A router with separate bands, or one with 2.4 GHz switched off, does not. Likely if the router has a name for each band.
2. **The name is hidden** (SSID broadcast off). `ATW` and the `AT+CONFIG` list skip hidden networks. Joining by typed name, `ATW"Pringles,PASSWORD"`, works for hidden names; the `AT+CONFIG` menu offers no typing.
3. **The `AT+CONFIG` list is cut at 20.** Where many neighbours' networks and mesh nodes answer, a weaker one can fall off the end. `ATW` has no such limit.
4. **One scan, 300 ms a channel.** A single pass can miss a network that answers late. Scanning two or three times often shows it. A very weak signal (the card's antenna is outside the case, its position matters) behaves the same.
5. **Router settings the ESP32 cannot use:** WPA3-only, 802.11ax-only (Wi-Fi 6-only) mode, or a 40 MHz-only 2.4 GHz channel setup. These usually block joining rather than listing, so they fit "joined badly" better than "not listed". Whether the card's Zimodem build supports WPA3 is not known.
6. **Channel 12 to 14.** The ESP32's default world setting scans channels 12 and 13 passively. A US router uses channels 1 to 11, so this should not apply, but check the router's channel.

Next check, no code (Robert on the board, in Veranda's Term, which finds the modem's speed by itself): `ATI`, then `ATW` three times, then `ATI2`. If Pringles still never shows: on the router, switch on a 2.4 GHz name (or find which name the 2.4 GHz band uses), or test with a phone hotspot set to 2.4 GHz. If it shows: `ATW"Pringles,PASSWORD"` then `AT&W`. Write the output down; this is also the first real test of what the card prints. (Passwords typed in Term appear on screen; nothing is stored by Term unless Capture is on.)

## 4. The plan: an app "Veranda Wi-Fi" kept apart from the core

### Where it lives

- A new program `apps/wifi/` on branch `wifi`, a Veranda application in C like `apps/term` and `apps/about` (made from the SDK's `template/c` with `newapp.py`): `app.hdr`, `Makefile`, icon files, `wifi.c` (window, list, dialogs), `zim.c` (the modem conversation), `README.md`, and the manual page `docs/manual/Wi-Fi.md`.
- **No upstream file is patched.** Upstream's `tools/mkdist.sh` lists every program by hand (`app apps/term ...`). Our `tools/wifi/build.sh` builds the package with the unmodified `mkdist.sh`, then builds `apps/wifi` against the SDK that `mkdist.sh` left in its work folder, copies the program into `VERANDA/APPS/Internet/` and runs `tools/mkmanifest.py` again (the way `tools/ci/build.sh` does) so `UPDATE.LST` lists it. Upstream merges stay clean. If Marcin wants the app, the upstream change is one `app` line.
- Licence: MIT, our own code with Robert's copyright line; anything derived from the template or from Veranda's own source keeps Marcin Spoczynski's MIT notice in that file and goes into the credits (below).

### What the app does

1. **Find the modem:** `ser_probe()` / `MODEM.CFG` as the other programs, `ser_sync` for the rate (57600). Shows "no card", "modem does not answer" like About does.
2. **Status line:** firmware (`ATI`), joined name and IP (`ATI` last lines and `ATI2`), MAC (`ATI6`). A "Check connection" button runs `AT+PING"example.org"`.
3. **Scan:** `ATW` into a list: name, signal as bars (from the RSSI in brackets), a lock for `*`. Sorted by signal. Says plainly: "Hidden networks are not listed; the card uses 2.4 GHz only." Scan again button; a progress line (the scan blocks the modem for several seconds, so the app waits with a 15 s timeout and keeps its window alive, as `vrnet` does).
4. **Join:** pick a network, password box (asterisks, with a Show option), then `ATW"SSID,PASSWORD"` with a 15 s timeout; shows OK/ERROR, then the IP. "Other network..." takes a typed name for hidden networks. SSIDs with a comma or a double quote are refused with an explanation (Zimodem cannot take them).
5. **Save to the modem:** `AT&W` after a good join (see the open question about the baud rate).
6. **Known networks:** `/VERANDA/.SYSTEM/WIFI.LST`, one line each, plain text like `FTP.SITES` (the Network setup page already warns that keys are plain text on the card). A "Use known network" button scans, picks the strongest known one, joins it and saves it. This is what makes it maintainable: the modem keeps one network, Veranda keeps several (home, phone hotspot, a friend's).
7. **Later (not in the first cut):** fixed IP; "join at start" when the modem says `ERROR ON <ssid>`; a link from About this X16.
8. **Leaves the modem as found:** `ATZ` at the end, so the packet profile of the network programs (they send their own) is not disturbed.

### How it gets onto the SD card

The card is in the X16, so the first copy needs the card out once (E: on the laptop), because the app is what gives the board Wi-Fi:

- First install: copy `Veranda Wi-Fi.cvt` from `build/wsl-dist/VERANDA/APPS/Internet/` to the same folder on the card. One file. Veranda's desktop finds it through the folder scan; no registration is needed (to be confirmed on the board).
- Later installs, once Wi-Fi works: Veranda Update from the laptop (`python PC/update_server.py build/wsl-dist`, port 8644, plain TCP, home network only). The build writes a new `UPDATE.LST` with our app listed, so Update's size and CRC check, undo and resume cover our app too. This is also the path phase 3 can start from.
- Veranda Update from GitHub does not know our app. It lists differences against upstream's `UPDATE.LST`; whether it leaves an unlisted file alone is to be checked on the board before the first update from GitHub. Until then, prefer the PC server for our own build.
- Setup's first-run bug (it moves `UPDATE.LST`, `SHOP.LST` and `STATIONS.TXT` into `/DOCUMENTS`) is avoided as before by the pre-made `LAYOUT.LOG` and `FOLDERS.LOG`; do not delete them.

### Open question: the saved baud rate

`AT&W` stores the modem's current baud rate. Veranda runs the modem at 57600 (it moves it with `ATB`), and 115200 on the card is the rate it starts at (from the Veranda docs). If the app saves while at 57600, the modem starts at 57600 next time. Veranda copes (it tries five rates). Other X16 terminal programs that assume 115200 would not. Choices: (a) save at 57600 and say so; (b) switch the modem back to 115200 around `AT&W` (`ATB115200`, save, `ATB576`), which keeps the factory rate. Recommended: (b), but it needs a board test, so the first version should only save when asked and show the rate (`ATI1`/`ATI5` show `B<rate>`). **Robert decides.**

### Testing without the board

- Stock x16emu r49 on DADS has no `-uart` option. Veranda's own gates use the fork `veranda-x16/x16-emulator` branch `modem` (a Zimodem 4.0.2 model, `-uart 9FE0 modem`), pinned at commit 97ffc0e by `tools/ci/setup.sh modem`. It models what Veranda's programs send; it has no `ATW`/`AT&W`/`ATI2`, so we add a small fake (a Wi-Fi scan list, join success and failure, a stored name) either as a patch on our branch of that emulator or in a Python modem on a TCP port (`-uart 9FE0 tcp:`, like Veranda's `tests/zimreal.py`). The Python route needs no emulator build.
- Building the fork needs SDL2 and a C compiler. DADS has SDL2 2.30.11 and mingw-w64 under `D:\Vintage\tools` and the winget packages; WSL has gcc but no SDL2 development files and no sudo. First attempt is a Windows build. Not tried.
- Board tests are the final check; the emulator's modem answers at once, and Veranda's own notes say it hid real-card faults before (NET.md, V211-V213).

## 5. First steps, in order

1. **Robert, on the board (no code):** the Term check in section 3. It answers the Pringles question and shows the real output format. *(Robert's step.)*
2. **Scaffold `apps/wifi`:** run `newapp.py "Veranda Wi-Fi" apps/wifi` against the SDK in the build, add the hook to `tools/wifi/build.sh` (build the app, copy it, re-run mkmanifest), and build a package that holds an empty "Veranda Wi-Fi" window. Prove it appears in an emulator run of the package (the card image tool `tools/vcard.py` is already in `D:\Vintage\tools\veranda\smoke`). One commit, no upstream file touched.
3. **The modem conversation (`zim.c`)** with a unit test against a Python fake for `ATW`, `ATI`, `ATI2`, `AT&W` output; then the list and status screens.
4. **Join, known networks, save.** Emulator with the fake; then the board.
5. **Board test, one card visit,** then Update-from-PC for later builds.

## 6. What Robert has to test on the board

- Step 1 above (Term, `ATI`, `ATW` x3, `ATI2`) and, if it helps, a 2.4 GHz phone hotspot.
- When the app exists: scan shows his networks; join with the right and a wrong password; the IP shows; power-cycle the X16 and see that it rejoins by itself (the saved name); a second saved network; unplug-and-replug of the card is not needed.
- That the first install copy (one file) shows the app on the desktop.
- That Veranda Update from the PC server updates only changed files and leaves the Wi-Fi app working.

## 7. To report upstream (Veranda, github.com/veranda-x16/veranda; nothing sent)

- `apps/console/con.cfg` and `con.h` use the name `con`, which Windows treats as a device name: `git clone` fails there with "invalid path". (Worked around locally with a sparse checkout; see `tools/wifi/README.md`.)
- On Windows, `cl65` loses the quotes of `-DVR_BUILD='"..."'` in the apps' Makefiles, so the package builds on Linux or WSL only.
- `tools/vpack.py` writes the current time into each `.cvt` header, so two builds of one tag differ in 3 bytes per file. A `SOURCE_DATE_EPOCH` setting would make the release reproducible.
- The first-run Setup behaviour that moves `UPDATE.LST`, `SHOP.LST` and `STATIONS.TXT` into `/DOCUMENTS` (known to us from the 2026-12-11 install; whether upstream knows is not checked).
- Veranda Web's no-modem message (`apps/web/ptext.c`) points to "Term: AT+CONFIG"; with a Wi-Fi app it could point there instead.
- If the Wi-Fi app works and Robert agrees: offer it as a pull request (MIT) and the `Network-setup.md` page changed to use it.

To Zimodem (Bo Zimmerman, Apache-2.0), only if Robert wants it: `ATW` and `AT+CONFIG` hide hidden networks, give no channel or security type, and the menu stops at 20.

## 8. Credits and licence notes (Robert's rule: copied code keeps its notice and is credited)

Nothing is copied yet. The credits log `D:\Vintage\docs\gui\CREDITS.md` has the sources of this session. Planned:

| What | Licence | How it will be used |
|---|---|---|
| Veranda (apps, SDK, `template/c`, `vrser`) by Marcin Spoczynski | MIT | The app is built on the SDK and starts from the template; any file derived from them keeps his MIT notice. |
| Zimodem by Bo Zimmerman, command set and output formats | Apache-2.0 | Read for the protocol; no code copied. Credited as the modem firmware. |
| Packet16's way of talking to the modem (inside Veranda's `vrnet`) | MIT (Veranda says: used with the author's permission) | Only if `zim.c` reuses its line reader; then credited. |

## 9. Decisions for Robert

1. The saved baud rate: (a) save at 57600, or (b) switch back to 115200 around the save. Recommendation (b).
2. Whether the app lives in `Internet` (recommended, next to Term) or `Tools` (next to About this X16).
3. Whether to try the Linux build of the modem emulator, or the Python fake first (recommended).
4. Whether to pull the SD card once for the first install (needed), and when.
5. Whether to offer the app and the upstream notes to Marcin after it works.

## 10. Board test and pulling builds from the laptop (added 2026-12-12)

- Board-tested 2026-12-12: join works on the real card (Robert joined Wi-Fi with Veranda Wi-Fi on his X16, and Veranda Web then reached the internet). Scan, hidden names, save in the modem and the known list: not reported on the board yet.
- Pulling a build from the laptop through Veranda Update's "a PC on my network" source, what Update does with an app that is not in UPDATE.LST (it keeps it: Update never deletes a file its list does not name), the exact steps on the X16, and the phase 3 notes (pushing any app build and running a smoke test on the hardware) are in the next document: docs/wifi-phase3-notes.md in the repository (a copy: D:\Vintage\docs\gui\veranda-wifi-phase3-notes.md).
- The scripts: tools/wifi/serve-package.sh (the 1.0.8 release the card has, plus Veranda Wi-Fi, with a manifest that is the release's plus one line), tools/wifi/serve-wifi.cmd (builds it and serves it on port 8644), and VS Code tasks of the same names.
