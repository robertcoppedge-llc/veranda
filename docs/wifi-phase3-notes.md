# Veranda Wi-Fi: pulling builds from the laptop, and phase 3

Written 2026-12-12 (Chicago time), branch `wifi` of the local Veranda copy. Read in the 1.0.8 source: marked "read". Run here: marked "tested". Not run on the X16: marked "not tested on the board".

## 1. What Veranda Update does with an app that is not in UPDATE.LST (read)

**It keeps it.** The GitHub channel and the PC channel (`PC/update_server.py`) are the same code: apps/update/job.c and man.c do the work, and only the address the list and the files come from differs (main.c, cfg.c: `source=github` or `source=pc`, `pc=host:port`).

- job.c's header says it: "every file the manifest does not name stay as they are; a file no longer in the manifest is not deleted". The only `FDelete` in the program removes a downloaded temporary file. docs/manual/Veranda-Update.md says the same ("What it never touches": `/DOCUMENTS`, the settings in `/VERANDA/.SYSTEM`, any file the list does not name).
- Check compares each file the manifest names with the card's file (size and CRC-32): new, changed or same. A file the card has that the list does not name is not looked at.
- Update fetches only the new and changed files to `/VERANDA/.SYSTEM/UPD/`, checks each, and only when all have come whole moves the card's old files to `/VERANDA/.SYSTEM/OLD/<build>/` and the new ones into place (apps and other files first; the system files, which need a restart, last). One undo is kept.
- **Undo last update** puts back what the update replaced and removes only the files that update added. A file the update never touched stays.
- The "opt" lines (Veranda Shop's optional programs) are fetched only for a card that already has them; a card without them gets nothing, and none is deleted.
- Limits worth knowing (man.c, `okpath`): paths must start with `VERANDA/`, `PC/` or `DOCUMENTS/`, be 63 characters or fewer, and may not contain `/.` or `..`; `VERANDA/UPDATE.LST` and any `.CFG` are never written. Our program's path (`VERANDA/APPS/Internet/Veranda Wi-Fi.cvt`) passes.
- The one way an update can take something away from Robert's card is a package whose files differ from his, because Update then replaces them (the old ones go to OLD/ and Undo gets them back). That is why the package served below is the release's own bytes plus one file.

## 2. Serving the wifi branch's package from the laptop

### The package: the release the card has, plus Veranda Wi-Fi

`tools/wifi/serve-package.sh` (through `mkserve.py`) makes `build/wifi-serve/`:

- The 1.0.8 release zip (`D:\Vintage\tools\veranda\1.0.8\veranda-1.0.8-sdcard.zip`), unpacked unchanged: all 67 files of its manifest, including Veranda Write, Calc and the other programs from Veranda's sibling repositories.
- `Veranda Wi-Fi.cvt`, built from this branch, added under `VERANDA/APPS/Internet`.
- A new `UPDATE.LST`: the release's manifest read and written back with `tools/mkmanifest.py`'s own code, with one more `file` line. Build id `wifi-<commit>` (an `x` is added when apps/wifi has uncommitted changes), the build date, version 1.0.8. The release's pack, z and tag lines are left out (the pack is a GitHub asset; the PC source does not use it).
- `mkserve.py` stops with an error unless every line of the release's manifest is still there unchanged, the only new line is the Wi-Fi program's, and every file the manifest names is on disk with the size and CRC-32 it says. The 68 "opt" lines (the Shop's programs and doc samples) stay, with no files behind them, as in the release.

Why not the package `build.sh` makes: it has none of the sibling programs (so its manifest would not carry their updates), and every `.cvt` in it differs from the card's in the 5-byte pack time that `tools/vpack.py` writes (so Update would fetch about 1 MB it does not need). The kernel files are not touched either way, so no restart.

What Update will show on the first Check: **1 changed file, Veranda Wi-Fi.cvt (about 19 KB)** (the copy on the card was built earlier, so its pack time and CRC differ; with a byte-identical file it would say "Up to date"). The `UPDATE.LST` on the card is replaced by ours last, so About this X16 then shows build `wifi-<commit>`.

### Starting it

- VS Code: Terminal > Run Task > **"Veranda Wi-Fi: build package and serve it to the X16 (port 8644)"**. It builds in WSL, makes the package, prints the laptop's addresses and serves on port 8644 until you close the terminal or press Ctrl+C. **"... (no build)"** reuses the last build's program. **"Veranda Wi-Fi: make the package only (selftest)"** makes it, serves it on a spare local port for a moment, fetches the list and all 65 files over HTTP, checks their CRC-32 and stops the server.
- Or `tools\wifi\serve-wifi.cmd [--no-build]` (same thing).
- The server is `C:\Python314\python.exe build\wifi-serve\PC\update_server.py` (the one in the package: Veranda's, unchanged). It runs in Windows, not WSL, because a server inside WSL is not on the LAN.

### Address and firewall (read from this laptop, 2026-12-12 09:25 Chicago time)

- DADS (this laptop) is **192.168.4.46** now on the Wi-Fi network "Pringles 2" (255.255.252.0, i.e. 192.168.4.0 to 192.168.7.255; Windows calls it Private). It is not 192.168.4.40 any more: DHCP gave out another address, and nothing answered at .40. Use the address the server prints at its start, or `ipconfig`, whenever you start it.
- Windows Firewall: inbound rules already allow `C:\Python314\python.exe` ("Allow Python Core Executable", any profile, any protocol and port; and "Python" for the Public profile). So **no rule is needed** as long as the server is started with that exact Python, which the script does. If another Python is used, Windows asks the first time (Allow on Private networks) or an inbound TCP 8644 rule for it is needed. Not changed here.
- Tested: the server started from Windows listened on 0.0.0.0:8644 and answered a request to 192.168.4.46:8644 (UPDATE.LST, 200, 10,507 bytes), then was stopped. A request from the laptop to its own address does not go through the firewall, so a request from the X16 is the real test of that.
- The server only talks to private addresses (loopback, 10/8, 172.16/12, 192.168/16) and sends plain HTTP, and serves the whole package: only on the home network, never forwarded.

### The steps on the X16 (Robert)

1. The X16 is on the same Wi-Fi network as the laptop (it is, if Veranda Web works).
2. On the laptop: run the VS Code task above and leave its terminal open. Note the address it prints (`192.168.4.46:8644` at the time of writing).
3. On the X16, close Veranda Wi-Fi if it is open, then open **Veranda Update** (in the Apps folder: VERANDA/APPS/Veranda Update.cvt).
4. **Settings > Source...**, choose **a PC on my network**, type `192.168.4.46:8644` (the address the laptop printed, with :8644), OK. (Kept in `/VERANDA/.SYSTEM/UPDATE.CFG`.)
5. **Update > Check** (C). Expect "1 changed file". If it shows more, or system files, stop and say so: the package is not what it should be.
6. **Update > Update** (U), confirm. When it ends there is no restart. Open Veranda Wi-Fi again; About this X16 shows build `wifi-<commit>`.
7. Optional: **Settings > Source...** back to **GitHub releases** (`veranda-x16/veranda`). Our program stays on the card either way (Update never deletes a file its list does not name).
8. Undo: **Update > Undo last update** puts back the program as it was before.
9. On the laptop: Ctrl+C in the terminal. (The server is not left running by the scripts.)

Not tested on the board: steps 3 to 8. The Windows server, the list, and every file's CRC-32 over HTTP were tested on the laptop.

## 3. Phase 3: pushing any X16 app build and running a smoke test on the hardware remotely

Goal: from VS Code on the laptop, send an app's build to the X16, run it, and bring back the result.

### What this work already gives (reusable)

- **The Wi-Fi link and its set-up** (Veranda Wi-Fi, `AT&W`): the X16 comes up on the network by itself at power-on.
- **The pull channel.** Veranda Update's PC source is HTTP from the laptop on port 8644. Its server only serves files its manifest names, each checked against its CRC-32 on every request, to private addresses. The package builder (`mkserve.py`) is a place to add a build: a dev build is one more `file` line.
- **vrhttp** (sdk/lib/net/vrhttp.c, vrhttp.h; read): a GET at a time from the main loop, with `hsink` called for the body's bytes, Range, redirects, chunked. A new Veranda app can fetch any URL on the laptop into a file this way. **vrnet** gives a plain TCP connection (`net_open`), so an app can also send something back.
- **Running a program from Veranda** (docs/manual/BASIC-and-back.md; API.md `ToBASIC`, read): an app calls `ToBASIC(command, TOBASIC_KEEP)`: Veranda stays in RAM, BASIC gets the command (the desktop's own "Run GAME.PRG?" types `LOAD` and `RUN` lines with `EXEC`), and when BASIC shows READY again it loads RBOOT and the desktop comes back. Limits (read): the program loads at $0801 and starts with a BASIC line (`10 SYS2061`); at most 38,657 bytes; RAM banks 1 to 43 on 512 KB (1 to 235 on 2 MB), because Veranda keeps the banks above; apps put aside with Alt+Tab are lost; the program has to go back to BASIC when it ends. Robert's rule that X16 apps stay out of Veranda's banks fits this.
- **Veranda FTP** (a client, read) can download from an FTP server on the laptop (for example pyftpdlib) into the card, and a double-click then runs a .PRG. Nothing new on the X16, but each step is by hand.
- **The emulator smoke tests** (`tools/wifi/smoke.sh`: fake modem plus the modem-capable x16emu and screenshots from a VRAM dump) are the model for the checks, so a hardware run can be compared with an emulator run of the same build.

### What is missing

1. A way to **start** a pushed build with no one at the X16. Update brings files but does not run them, and no Veranda app listens for a command. (read; nothing in the SDK listens: vrnet only opens connections out.)
2. A way to get the **result back**. A program run by BASIC has no network (it would have to drive the modem itself), so it should write its result to the card (a text file, and a VRAM dump if a screenshot is wanted, as the emulator's `-dump V` does) and Veranda reads that file when the desktop comes back.
3. A **screenshot on real hardware**: no Veranda function copies the screen to a file that was found (read: nothing in docs/manual for screenshots); an app can read VERA's VRAM through its registers and write a file, or send it over TCP (640x480 4 bpp is about 154 KB).

### Proposed shape (for Robert to decide)

**Phase 3a, no new X16 code, small.** Let `mkserve.py` take extra files (`--extra VERANDA/DEV/NAME.PRG=build\...\NAME.PRG`) so a dev build is one more `file` line in the manifest (any path under `VERANDA/`, kind `app`; read from man.c: Update makes missing folders). On the X16: Check, Update (a few seconds over Wi-Fi), then open the file in a folder window and OK. The program writes `RESULT.TXT` next to itself; Robert reads it on the X16 or says what it shows. Not tested on the board; a VS Code task "push a build to the X16" would be a wrapper around `serve-wifi.cmd`.

**Phase 3b, one new Veranda app ("Veranda Dev", MIT, our own, in `apps/dev`).** From the template, with vrhttp and vrnet. It asks the laptop (GET `/dev/next`) every few seconds when started (or from the Wi-Fi app's menu), downloads a PRG named in a small JSON or text list to `/DEV`, runs it with `ToBASIC(..., TOBASIC_KEEP)`, and when Veranda is back reads `/DEV/RESULT.TXT` and sends it to the laptop (GET `/dev/report?...` for a few lines, or a TCP connection to a laptop listener for a file). The laptop side is a small Python server next to `update_server.py` (the server's private-address check and CRC checks are worth copying; it is MIT, Marcin Spoczynski's, to be credited if its code is reused). A screenshot is a PRG-side `-dump V`-like routine writing VRAM to `/DEV/SCREEN.BIN`, turned into a PNG on the laptop with `tools/vram2png.py`.

What the app needs that is risky: a pulled program runs with the card's full rights, so the laptop address must be typed once and kept (as Update's source is), only on private addresses, and it asks before each first run ("Run NAME.PRG from 192.168.4.46?"). Only one test at a time: the PRG runs in BASIC's memory, and a PRG that crashes the machine (not back to BASIC) needs a power cycle by hand: that is the limit of "remote" without an SMC reset line. Veranda Dev could call `TOBASIC_RESET` only after the result file is written.

**Not worth doing first:** a remote desktop of the X16 (the screen over TCP) and the Wi-Fi modem's own remote commands: the modem is not reachable while the card sits in the X16 unless Zimodem is put in listen mode, which is a different tool (Zimodem's `ATPORT`, not used here).

### Open questions for phase 3
- How often may the app poll over Wi-Fi without the modem's keep-alive issues (the card's rate is 57600 in the app, 115200 for saves).
- Does the machine come back to Veranda after every kind of PRG exit (a game that resets, one that leaves BASIC at a different address)? The manual says only programs that return to BASIC come back.
- Credits: any code copied from Veranda (vrhttp, update_server.py, the template) keeps its MIT notice and goes in the credits list (D:\Vintage\docs\gui\CREDITS.md).

## 4. Phase 3, built (2026-12-12): Veranda Dev and x16push

Push only. The X16 never polls or pulls by default (Robert, 2026-12-12). The laptop connects to the X16; the X16 does not reach the laptop.

### Veranda Dev (apps/dev, Internet folder)
- While it is open it listens through Zimodem's server mode (ATA<port>, S0=1, ATF3 packets; the same command-mode packet path as Veranda Term's apps/term/tcp.c, MIT, Marcin Spoczynski). Port 6464 by default.
- The head of its window shows the X16's address and port, the paired laptop's address, the token and "Push only. Polling the laptop: off".
- Takes a connection, then AUTH <token>. One laptop address is kept, never a list (Settings > Laptop's address, or L; empty means the first connection with the right token pairs and is saved). A later connection from a different address is taken as well: the right token drops the old address and the new one is saved; a wrong token is hung up and the saved address stays. The token is 6 random characters made on first start (T makes a new one). Settings live in /VERANDA/.SYSTEM/DEV.CFG.
- Protocol (lines end in LF): X16 says "VDEV1 last=<project> result=<0|1> sub=1 pull=1 del=1 q=1" (sub=1: subfolders, since 2026-12-12; q=1: the waiting queue, since 2026-12-19). Laptop: AUTH <token>; PUT <project> <path> <size> <crc32> then the bytes (ACK every 1024 bytes); the X16 reads the file back from the card and checks the CRC-32, saying WAIT <bytes> every 4 KB while it does, then OK <crc32>; RUN <file>; GET (RESULT.TXT of the last project); STAT; BYE. <path> is a file name, or folders and a file name joined with / (CAVES/CAVE01.BD): see Subfolders below. A path with no / is byte for byte the old PUT.
- Files go to /DEV/<project>/. RUN refuses a file that does not start 01 08 ($0801) or is over 38,657 bytes, with a clear message. The program runs with ToBASIC(cmd, TOBASIC_KEEP) the way the shell's prg.c does (an EXEC script in the RAM bank just below Veranda's, at $BF00), so Veranda stays resident and RBOOT brings it back; START.REQ makes the desktop open Veranda Dev again, and the laptop can then fetch RESULT.TXT.
- Programs pushed must follow the quit standard: quit back to BASIC (READY.), never reset, and stay out of Veranda's RAM banks (236-255 on 2 MB, 44-63 on 512 KB). A program that resets the machine loses the return trip.
- **Subfolders** (2026-12-12; Robert: x16push pushes a folder whole, e.g. RockRunner's CAVES and HISCORES): <path> is 1 to 4 names joined with /, each 1 to 16 of A-Z a-z 0-9 - _ . and not starting with a dot, 47 characters at most. Veranda Dev checks every name before it touches the card, so an empty name (A//B, a leading or trailing /), "." and ".." (a leading dot is refused), an absolute path, a backslash, a colon or a wildcard are answered ERR and nothing is made; the project name is checked the same way (a / in it is refused). Missing folders below /DEV/<project>/ are made as the PUT arrives, one level at a time with relative ChDir/MkDir from the root, so nothing can land outside /DEV/<project>/. A top-level PRG over 38,657 bytes is still refused; a PRG in a subfolder is not (RUN starts only top-level ones). Veranda Dev has no delete command, so a folder made by mistake stays until it is removed from BASIC (DOS"CD:/DEV" then DOS"RD:NAME").
- **Big files, the card check, WAIT** (the TETRADS case): INGAME1.ZSM (114,590 bytes) timed out every time. The old Dev wrote the file one byte per FWrite, ignored FWrite errors, and after the last byte read the whole file back from the card in one go before answering OK: on a 114,590 byte file that readback ran longer than x16push's 20 s wait for one answer (the emulator measured 85 s for the whole file; INGAME0.ZSM at 55,948 bytes had squeaked through). Now Veranda Dev writes a whole packet per FWrite and checks the result (a card write error deletes the partial file and answers ERR), and reads the file back from its main loop in slices, saying WAIT <bytes> every 4 KB so the laptop knows it is alive. x16push treats WAIT as a keepalive (30 s for the next line); against an older Dev, which says nothing, it waits 30 s plus 1 s per 2000 bytes. The C stack of Veranda Dev is now 512 bytes (as Veranda Update's): the test build reports its deepest (VDEV CSTACK).
- Quit: Q, Ctrl+Q or Veranda Dev > Quit; it hangs up and closes the listener (ATZ) before going back to the desktop.
- Polling (P, Settings > Polling): an opt-in setting, off by default. In this version it is only a stored switch: the X16 polls nothing even when it is on.

### x16push (laptop)
    tools\wifi\x16push.cmd <X16 address> <project folder or PRG files> [--run [FILE]] [--fetch-result] [--token T] [--project NAME]
- Checks a PRG locally first (01 08, at most 38,657 bytes) and refuses with a clear message; the X16 checks again. A folder is pushed whole, subfolders and all, with its relative paths (CAVES\X.BD goes to /DEV/ROCKRUN/CAVES/X.BD); names the X16 would refuse are listed and nothing is sent (--skip-invalid pushes the rest). --project NAME/SUB/FOLDER puts the files into a subfolder; a letter outside A-Z a-z 0-9 - _ . in it is refused (it used to be dropped silently: ROCKRUN/HISCORES became /DEV/ROCKRUNHISCORES). Subfolders need a Dev with sub=1 in its greeting; an older one is told so before any byte is sent.
- The token is kept in %USERPROFILE%\.x16push.json after the first --token (or X16PUSH_TOKEN).
- --fetch-result waits (up to 150 s) for the program to end and Veranda Dev to come back, then saves RESULT.TXT to results\<project>\RESULT.TXT and prints it.
- Exit codes: 0 ok, 1 error, 2 refused, 3 timeout.
- VS Code tasks: "X16: push a build to Veranda Dev and run it" and "Veranda Dev: smoke test".
- Windows Firewall: nothing needed for x16push (outgoing connections). Serving the Update package (port 8644) still needs the inbound rule described in section 2.

### Smoke test (tools/wifi/devsmoke.sh): PASS on 2026-12-12
Modem fork x16emu plus tools/wifi/fakezim.py (now with Zimodem server mode: ATA, ATC0, ATC<n>, ATT, ATH<n>, ATZ). Wrong token refused; a 40,002-byte PRG refused by the X16 ("too big") and by x16push; tools/wifi/testprg/vdtest.c (1,096 bytes) pushed with its CRC-32 checked on the card, run, back to BASIC, back into Veranda and Veranda Dev, RESULT.TXT fetched ("VDEV TEST PRG RAN OK / SUM 1+2+3=6"). Screenshots: D:\Vintage\tools\veranda\smoke\shots\dev-listening.png, dev-push.png.

### Subfolder and big-file smoke test (tools/wifi/pushsmoke.sh)
Same setup as devsmoke. PASS on 2026-12-12 (new Dev, then the Dev before subfolders): a 30-file ROCKRUN-like tree (CAVES, HISCORES, DEEP/A/B, a 40 KB PRG in a subfolder, an empty file, a 1-byte file) pushed and compared byte for byte on the card; --project NAME/SUB; bad names listed with nothing sent (and --skip-invalid); --project A:B and ../X refused; 21 raw illegal PUTs (.., absolute, //, leading dot, colon, backslash, depth 5, 17-character name, trailing slash, project with slash, and more) all answered ERR with the card unchanged; the 114,590 byte TETRADS-size file went through in 60 s (85 s with the old Dev through the new x16push, which waits by size) and a push after it worked; the old Dev is refused for a folder push before any byte is sent. Deepest C stack of the 512-byte stack: under 64 bytes (VDEV CSTACK 0 of the 448 watched). devsmoke.sh (regression) also PASS.

### Installing Veranda Dev on the X16 (Robert)
1. On the laptop: VS Code task "Veranda Wi-Fi: build package and serve it to the X16 (port 8644)" (Windows Python, serves build\wifi-serve: 1.0.8 plus Veranda Wi-Fi and Veranda Dev). Leave its terminal open; note the address it prints (192.168.4.46:8644 at the time of writing). The inbound firewall note in section 2 applies.
2. On the X16: open Veranda Update (Apps). Settings > Source..., "a PC on my network", type 192.168.4.46:8644, OK (skip if it is still set from the Wi-Fi update).
3. Update > Check (C). Expect 1 or 2 changed files: VERANDA/APPS/Internet/Veranda Dev.cvt (new), and Veranda Wi-Fi.cvt if the build differs from the one on the card. Anything else, stop and say so.
4. Update > Update (U), confirm. Nothing is deleted. Undo last update reverses it.
5. Laptop: Ctrl+C in the server's terminal.
6. X16: open Internet > Veranda Dev. Write down the address, port (6464) and token from the top of its window.
7. Laptop: tools\wifi\x16push.cmd <address> tools\wifi\testprg build (or any small PRG) --run --fetch-result --token <token>, or the VS Code task "X16: push a build to Veranda Dev and run it". The first good push pairs this laptop; the token is remembered in %USERPROFILE%\.x16push.json.
Manual alternative: the staging folder D:\Vintage\tools\veranda\wifi-staging has both .cvt files for an SD copy.

### Still to test on the board
Zimodem's listener with ATF3 (does the unsolicited CONNECT come through, or wait for an XON), the ATC0 peer format, the real Wi-Fi address in the head, START.REQ and the EXEC script (DOS"CD:") from the SD card, RESULT.TXT writes on the card, transfer speed over Wi-Fi, token pairing, quitting cleanly (ATZ closes the listener), and a real project PRG that follows the quit standard.

### Follow-ups
- Add a "push to X16" task to the other X16 project repos (not done yet, by design).
- Polling: only if Robert asks for it.

## 5. Follow-up, 2026-12-12 evening: Wi-Fi at power-on, finding the X16, installing by push

### Why the X16 did not rejoin Wi-Fi at power-on (fixed in commit e4103ad)
Zimodem (the card's firmware) keeps a joined network only in its memory: ATW"name,password" joins, but the name and password are written to the card's flash only by AT&W, and the modem reads them at power-on and reconnects by itself (zcommand.ino: reSaveConfig, loadConfig). Veranda Wi-Fi only saved when the user pressed W after joining (the join message said so, but it is easy to miss), and at its start it read the status once: a saved network still connecting (the ESP takes a few seconds after power-on) showed as "Not joined".
Fix in apps/wifi: a join that works is saved at once (AT&W, at 115200 as before); at the start a saved network that is not up is looked at again (3 s apart, twice), then reconnected (ATC: Zimodem joins the saved network); with nothing saved, or a failed reconnect, the strongest known network (WIFI.LST) in range is joined, else the newest known one by name (hidden networks are not in scans); R reconnects by hand. A modem that is already joined is left alone ("Already joined: ..."). Emulator smoke: tools/wifi/smoke.sh runs bootup, bootdown and bootnone besides the old runs.
Networks joined before this change were never saved: join once more (it saves itself), or press W.
Not board-tested: how the card behaves at power-on with the saved settings, and whether ATC does what zcommand.ino says.

### x16push finds the X16
x16push without an address tries the kept one, else probes the laptop's own /24 (port 6464) for Veranda Dev's VDEV1 greeting and keeps the address in %USERPROFILE%\.x16push.json (re-found when it stops answering). The token is typed once (--token) and kept once the X16 accepted it. Finding does not pair or trust anything: Veranda Dev still checks the token. The right token replaces a paired address that no longer matches. x16push --find prints the address; a Wi-Fi module's MAC (from the ARP table) is shown as a hint when it is Espressif's.

### Installing by push (Veranda Dev INSTALL)
x16push --install "Veranda Dev.cvt" [--to VERANDA/APPS/Internet] writes the .cvt under a temporary name (~DEVIN.TMP) in its folder, reads it back from the card and checks the CRC-32, then vr_commit (the SDK's safe save: the old file is renamed aside, the new one takes the name, the old one is deleted last; a failure puts the old one back). Only .cvt files under VERANDA/ and not in a folder starting with a dot (.SYSTEM) or with ".."; folders are made if missing (so new groups can be created: --to VERANDA/APPS/MyGroup). The kernel (VERANDA.PRG, VERANDA.SYS, RBOOT) is not touched here: that stays with Veranda Update, which keeps an undo. The smoke test installs a new file, replaces it, refuses a wrong CRC (old file kept) and refuses .SYSTEM and "..".
The first install of Veranda Dev itself still needs Veranda Update (or the SD): nothing runs on the X16 to receive it. Once it is running, installing Veranda Dev.cvt over itself (the Internet folder) answers OK and the desktop opens the new file, so the copy in memory is not the one that stays. x16push waits for the new greeting. x16push --restart does the same leave-and-open without installing a file.

### Start with Veranda: not built (Robert to decide)
Veranda has two hooks: START.REQ (read once at each desktop start, deleted first) and AUTOSTART.cvt in the card's root (starts instead of the desktop). A START.REQ written by Dev would restart Dev after every Quit unless Quit deletes it, and a crash would restart it at every boot; the safe version is "Dev writes START.REQ while open and deletes it on Quit", which only brings Dev back after a reset or power cut while it was open. Not built; say if wanted.

## 6. LIST and FETCH, the hang of the second big PUT, and the idle drop (2026-12-13)

Protocol: docs/wifi-list-fetch.md (LIST and FETCH of any path on the card; pull=1 in the greeting). x16push --list PATH [-r] and
--get REMOTE [LOCAL] [-r] use it. Smoke test: tools/wifi/listsmoke.sh (x16emu): lists compared with the emulator's card (exact sizes, any folder,
"/" and below /DEV), files from 0 bytes to 114,590 fetched and compared, a name with a space (/VERANDA/APPS/Internet/Veranda Dev.cvt),
a whole folder fetched, 32 malformed or escaping paths refused (the session goes on, the card unchanged), a push after all of it, and the two big
files of the hang below in one session. (AI-assisted.)

**The code does not fit below $8800, so it is in an overlay.** Dev's main RAM ($0801 to $85FF with the 512-byte stack) had 380 bytes left. LIST, FETCH and INSTALL are
now in overlay 1 (app.hdr: overlays = banked, SDK cfg/app-c-ovl.cfg, "#pragma code-name OVERLAY1"); tick maps it (RAMBANK) before it calls them. The
Dev .cvt grew from 27,232 to 32,065 bytes; main RAM has about 408 bytes left.

**DEL and RMDIR** (del=1 in the greeting; Robert, 2026-12-13): DEL <path> deletes a file, RMDIR <path> removes an empty folder, answer OK or ERR <why>. Any absolute card path as LIST takes, but never "/" and /DEV itself (del_ok, one line to change). Both check the thing is there and is the right kind first (DEL of a folder: ERR a folder: use RMDIR) and check afterwards that it is gone; RMDIR leaves a folder with anything in it to the DOS, which refuses. x16push --del PATH ... and --rmdir PATH ...

**What the overlay may not hold:** the DOS does not take a name that sits in an overlay's bank ($A000 up). A FETCH that reopened the file by a name kept there got "read error 2" and closed the line; names for the DOS (the "/" of ChDir, the file's name) now stay in main RAM (sroot, INSTALL's iname buffer reused). Strings that only the CPU reads are in the overlay (OVL1RO).

**FETCH reads the file twice** (CRC-32 first, as the wire spec wants it before the bytes), and the second pass reopens the file: FSeek to 0 returns an error in x16emu.

**The hang (found in x16emu, 2026-12-13).** A PUT of two big files in one session (114,590 and 150,000 bytes, as TETRADS INGAME1 and INGAME2): the second one
timed out, and Dev never answered again. In the emulator the state was pst=1 (a packet's payload coming), pwant=254, plen=248: six bytes of a
packet never arrived. The UART's overrun flag was set (Dev's window now says "A packet came short (lost 0, overruns 1)"): the bytes were lost
in the chip's 16-byte FIFO, not in Dev's ring. The old Dev waited for those bytes for ever, and it only sends an XON (the packet pull) when no packet is coming. So the
modem waited for an XON and Dev waited for bytes: that is the lock-up, and "TCP accepts but closes with no greeting" follows (the modem takes the connection, Dev never
says CONNECT). The old Dev got out of it only when the modem's NO CARRIER text happened to fill the packet.
Fixed: a packet that stops for 2 seconds drops the session at once (the part of the file is deleted, the modem hung up, Dev ready for the next one);
a session that sends nothing for 90 seconds is dropped too (a transfer, a verification or a listing in progress is not idle); x16push sends the
file again (3 tries).
**Why bytes were lost in the emulator:** the emulator's card folder was on a Windows drive seen from WSL (/mnt/d), whose writes stall the emulator for a moment, and a stalled
emulator lets the UART overrun. With the card folder on the Linux disk (listsmoke.sh: LSDIR=/tmp/...) two big files go through with 0 overruns. So the emulator
overruns were a test artefact, but the lock-up they exposed was real. What stopped the real board's polling is not proven: Veranda polls the UART 16 times a frame (every 1 ms; 11 bytes at 115200 baud, 6 at 57600 baud), so
anything that holds interrupts off for more than 1 or 2 ms (an SD write, the Wi-Fi card's burst) loses bytes. If it happens on the board again, the counts in the message say so, and
the session now ends instead of locking up.
**Screen saver.** Veranda's screen saver and blanking (blankDelay, 600 s by default) go on without input from the X16's own keys and pointer, and a push
gives none. The program goes on while the saver shows, so it is not the cause of the stall seen in the emulator, but Dev now sets blankDelay to 0
while a laptop is connected and puts the old value back when the session ends or Dev quits.

## 7. A waiting line, a screen on request, and the 38,657-byte line (2026-12-14)

Dev still serves one session. The modem may hold two more sockets; Dev takes the next when the session ends (BYE, idle, or a short packet) and hangs up a third. SESS answers `OK wait=` and the count. D drops the session that is open. A log line is not drawn when a connection joins the queue: drawing during a transfer overran the UART and dropped a large INSTALL. x16push --shot FILE asks for the screen; Dev answers `VRAM 131072` and then 128 KB of raw VERA memory (address 0, then the high 64 KB). That is a picture on request, not a remote desktop. A PRG over 38,657 bytes is still refused (PUT, RUN, and x16push); the refusal says a loader PRG under that limit, in the same folder, can load the rest. The number is BASIC's area and is not raised. devsmoke.sh checks the queue, the 131,072-byte screen, the loader sentence, and the earlier push, install, and restart cases. (AI-assisted)

The greeting now includes `q=1`. A queued client is sent `BUSY <pos> <n>` at the next safe point (not mid-PUT/SINK, and not while AT&K0 or a modem command is outstanding). A fourth connection gets `BUSY 0 2` and is hung up. `SESS LIST` reports the active slot and the queue; `DROP 1`, `DROP 2`, `DROP 0` and `DROP SELF` drop a waiter or the caller's own session. `NO CARRIER` prunes a queued id. See section 20.

## 8. Holding a PUT in RAM banks (2026-12-16)

A 64 KB control file at 57600 took 33.3 s (about 1970 bytes/s) and the card's CRC-32 matched. The same file at 115200 got a clean STAT, then the X16 closed the connection 8.8 s into the body and stepped back to 57600. The UART, the crystal, and the wire carried the short STAT text at 115200. The drop is the receive poll, not a dead port.

`sdk/lib/vrser.s` polls the 16C550 from VERA's line interrupt and leaves the chip's own interrupt off. `ser_fast` 1 waits 30 steps (57600 and, before this change, 115200): about 6 bytes at 57600 and 12 of the 16-byte FIFO at 115200. An SD write that holds interrupts off for a few milliseconds overflows that FIFO. The card ignores RTS, so the ring's flow control does not help. 115200 now uses `ser_fast` 2 (15 steps, about 6 bytes a poll, the same margin 57600 already had). 230400 stays on that same step. 460800 and 921600 stay on the tighter steps, which can still overrun across the vertical blank.

The card write is no longer in that window. `BankAlloc` takes 4 banks (32 KB), or 2, or 1, after the UART's own bank. `BankCopy` (kernel, about 12.75 cycles a byte on a long run, and it puts the caller's bank back) copies each packet from `stage` into those banks. Dev ACKs a 1024-byte chunk while the next chunk still fits. When it would not, or the file ends, Dev writes the banks to the file and only then ACKs, so the laptop is waiting and no payload is in flight while the DOS has interrupts off. The read-back CRC-32 is unchanged: it checks the card, and a hash of the bytes as they arrived would not. With no free bank, Dev writes each slice as before.

`FWrite` reads the caller's bank. The flush maps the hold bank from main RAM and restores the overlay bank after. A copy routine in x16-lib would be a second copy of `BankCopy`, which is already resident and faster than a per-byte bank switch, and Dev has no room for it. Dev's transmit buffer is 1356 bytes so the link still ends at or before $85FF. A FETCH still fills four 256-byte reads when the buffer is empty.

The control-file numbers, and the empty row for this bank-hold build, are in [wifi-speed-reference.md](wifi-speed-reference.md).

## 9. One XON ahead during a PUT (2026-12-16)

The bank hold left 57600 at about 1,970 B/s. Dev asks for one modem packet and waits until it is in before the next XON. A packet is at most 254 bytes, about 47 ms at 57600, and the control file took about 128 ms a packet. The next XON now goes out when that packet's header arrives, and only then: a file is open, the hold banks are in use, this packet will not finish the 1,024-byte chunk or the file, and the hold can take this chunk and the next. The ACK and the card write still run with no packet in flight. `net_ahead_on()` is not called. Installed 16 Dec 2026 about 12:44 PM CT, CRC-32 `c5488739`. Two control-file sends at 57600 were each 30.9 s, about 2,120 B/s, card CRC matched. The bank-hold sends were 33.2–33.4 s. 115200 was not tried. The UART's own receive interrupt is still off. The transmit buffer is 1004 bytes so the link ends at `$85BA`. The running numbers are in [wifi-speed-reference.md](wifi-speed-reference.md).

## 10. The UART's receive interrupt (2026-12-16)

`ser_open` asks for IER `0x05`, the same bits Veranda Term uses when its I setting is on: received data available and receiver line status. `SerIrq` drains the FIFO on that interrupt as well as on VERA's line poll. Installed 16 Dec 2026 about 1:05 PM CT, 36,891 bytes, CRC-32 `ceb826cc`. The link still ends at `$85BA`.

57600 was 30.86 s, 2,123 B/s, the same as the XON-ahead sends. 115200 finished: 25.81 s, 2,539 B/s, card CRC matched, STAT stayed at 115200. The restore send at 115200 was 25.72 s, 2,548 B/s. 230400 closed the connection at 2.44 s and Dev stepped back to 115200. The link was left at 115200. Kevin's shared card-status interrupt is not this pin. The numbers are in [wifi-speed-reference.md](wifi-speed-reference.md).

## 11. Stay on the UART during a PUT (2026-12-16)

The one-XON-ahead send and the UART interrupt left 57600 at 30.86 s and 115200 at 25.8 s. A 254-byte packet at 115200 is about 22 ms on the wire, and the main loop was not back at the ring until the packet was already there, so the next XON did not overlap the payload. While a PUT is open, `tick_main` keeps reading for up to half a second before it returns to the kernel. The rate line is not drawn during that. The hold still flushes with no packet in flight, and the read-back starts only after `fh` is cleared. The transmit buffer is 940 bytes so the link ends at `$85E6`.

Installed 16 Dec 2026 about 1:35 PM CT, 37,145 bytes, CRC-32 `f4f0da42`. 57600 was 30.7 s, 2,133 B/s. 115200 was 25.5 s, 2,573 B/s. Both matched the card CRC, and both sit on the previous samples. The STEP toward 230400 did not come back: port 6464 accepts and closes with no bytes. The numbers are in [wifi-speed-reference.md](wifi-speed-reference.md).

## 12. A burst of XONs (2026-12-16)

258 packets, and about 75 ms of them is not wire time at either rate. Polling tighter did not remove it, and `ATS40=254` is already the packet these transfers use. While a PUT is open, a header asks for enough further packets to have four in flight, and only for bytes still inside the current 1,024-byte chunk. The hold still flushes with nothing in flight. The transmit buffer is 620 bytes so the link ends at `$85D1`. Installed 16 Dec 2026 about 2:18 PM CT, 37,399 bytes, CRC-32 `25364de9`. 57600 was 30.5 s, 2,147 B/s. 115200 was 27.5 s, 2,384 B/s. Both matched the card CRC. 230400 was not tried. The link was left at 115200. The burst did not beat the single-XON pump (30.7 s and 25.5 s). The numbers are in [wifi-speed-reference.md](wifi-speed-reference.md).

## 13. A raw file body (2026-12-16)

`ATF3` made every 254 bytes its own packet and its own XON, and that 75 ms stayed when several XONs were queued. A build set the listener to `ATF0` before `ATA`. Installed 16 Dec 2026 about 2:27 PM CT, 37,653 bytes, CRC-32 `36180159`. It greeted once and then port 6464 accepted and closed with no bytes. No control-file time. `ATF0` has to wait until the listen is up. This tree is the XON-burst Dev again so the next install answers. The note is in [wifi-speed-reference.md](wifi-speed-reference.md).

## 14. Packets with flow control off (2026-12-16)

Zimodem's `ATF0` is RTS/CTS, not a raw socket stream. `ATF3` stays the listener. After a PUT's GO has been answered, Dev sends `AT&K0`. On the X16 build of Zimodem that turns flow control off and leaves the packet flag set, so `sendNextPacket` keeps going without another XON. `ATF3` is sent again before the card read-back, and again if the session drops. An XON is not sent while flow control is off, because the modem would take it as a command character. The transmit buffer is 420 bytes so the link ends at `$85D7`. Overlay 1 is unchanged and still ends at `$BFF6`.

Installed 16 Dec 2026 about 4:51 PM CT, 37,653 bytes, CRC-32 `89295795`. 57600 was 30.43 s, 2,153 B/s. 115200 was 25.36 s, 2,584 B/s. Both matched the card CRC, and a fetch of all 65,536 bytes matched. 230400 was not tried. The link was left at 115200. These sit on the receive-pump samples (30.7 s and 25.5 s). Turning flow control off for the body did not remove the 75 ms. The numbers are in [wifi-speed-reference.md](wifi-speed-reference.md).

## 15. Where this stands (2026-12-16)

The 75 ms a packet is one pass of Zimodem's loop. `sendNextPacket` sends one packet and returns, and `AT&K0` already left the packet flag set so no XON is required. A rewrite of Dev that stays in this command mode keeps that ceiling. 230400 only removes about 3 s of wire time, and it has dropped the link twice.

## 16. The card left out of the time (2026-12-16)

`SINK <size> <crc32>` is a PUT with no directory, no file, and no read-back. The same 1,024-byte ACKs run, and `AT&K0` still follows GO, with `ATF3` queued again before `OK`. The CRC-32 is of the bytes as they arrived. The command's code is in overlay 1. The on-screen log is 3 lines so that bank ends at `$BFF4`. The transmit buffer is 296 bytes and main RAM ends at `$85F1`.

Installed 16 Dec 2026 about 5:16 PM CT, 37,907 bytes, CRC-32 `a4c3dbbb`. 57600 was 22.52 s, 2,910 B/s. 115200 was 23.62 s, 2,775 B/s. Both matched CRC-32 `0b073b6e` in memory. Nothing was written, so there was no fetch. 230400 was not tried. The link was left at 115200.

Next to the flow-off PUTs (30.43 s and 25.36 s), the card was about 8 s at 57600 and about 1.7 s at 115200. With the card gone, 115200 was slower than 57600. The packet loop is already about 22 s. A tighter card copy is the smaller slice. A transparent stream (`ATO` or `ATD` with no number after GO, one escape at the end, no ACK every 1,024 bytes) is what can move the 22 s. A Zimodem change that sends more than one packet per loop is the other route. `ATS40` is already 254. The sheet is [wifi-speed-reference.md](wifi-speed-reference.md).

## 17. Overlap, the keeper, and TCP (2026-12-16)

Writing the 32 KB hold while the next bytes arrive can hide the card time behind the receive. The `SINK` times are the floor: 22.52 s at 57600 and 23.62 s at 115200. The card's share of a stored PUT is about 8 s and about 1.7 s, writes and read-back together. Overlap covers the writes. The read-back still ends the file unless the next file's receive covers it. `FWrite` has to leave the UART interrupt running. The 16C550 holds 16 bytes, and a card stall with the next packet already coming has dropped sessions on this board.

Flow off is the fastest run that stored the file and stayed up: 30.43 s at 57600 and 25.36 s at 115200, card CRC matched, fetch matched, link left at 115200. `SINK` was faster and stores nothing. The receive pump stored the file at 30.7 s and 25.5 s. The packet write and the bank hold finished at 57600, and 115200 closed the link. `ATF0` before `ATA` took the listener down.

The laptop is already on TCP. `x16push` connects to port 6464, and Zimodem's read of that socket is the acknowledgement the laptop retires. The X16 sees UART packets after that. A byte lost on the UART is the X16's to repair. Zimodem keeps the last few packets and `ATL` sends one again. Dev hangs up on a CRC-8 miss or a short packet, deletes the partial file, and `x16push` sends the whole file again. `ATL`, or a PUT that resumes from the last 1,024-byte ACK, finishes a damaged run and leaves the 22 s in place. `vrnet` already sends `ATL` when a program calls `net_resend_on`. Ask uses it. Dev now sends `ATL` itself during a transfer (section 19). A TCP stack on the 6502 would do that recovery with the X16 as the endpoint, which needs the ESP to bridge IP, and the bytes would still cross this UART one packet per modem pass.

## 18. The ROM, and a start without Zimodem (2026-12-16)

Zimodem is the firmware on the TexElec card's ESP32. The X16 ROM (r49) has the IEC disk bus and I2C. It has no 16C550 driver, no Wi-Fi, and no TCP. `vrser` is Veranda's UART driver. `vrnet` is Veranda's Zimodem client.

A from-scratch transfer still needs a program on the ESP32. The one that can leave the 22 s is a pipe: hold the TCP socket, write a framed stream to the UART, resend a span until the X16 takes it. The X16 side is `vrser` plus a length and a CRC. Espressif's AT firmware is the same shape as Zimodem and is not in the ROM. Reflashing the card replaces the firmware Term, Update, FTP, and the other `vrnet` programs speak. A pipe for the transfer only, with Zimodem restored after, keeps those programs.

## 19. 115200 and ATL (2026-12-16)

Dev opens at 115200. A CRC-8 miss, or a short packet during a transfer while the receive ring is empty, sends `ATL` up to three times and keeps the file open. The modem's answer is the packet again. After three misses, or when later bytes are already buffered, the session drops and `x16push` sends the whole file again. PUT still writes the card. The log is one line. Main RAM ends at `$85CC`, overlay 1 at `$BFD3`. Copied onto the card about 10:18 PM CT (`E:`), 38,415 bytes, CRC-32 `0ac2b102`. The previous file is `C:\Users\rober\AppData\Local\Temp\Veranda-Dev-a4c3dbbb.cvt`. The card was not back in the X16 yet. The sheet is [wifi-speed-reference.md](wifi-speed-reference.md).

The original X16 SD card (`D:\Vintage\x16-sd-original`) ships `APPS\ROMTERM.PRG`, version 1.23 (2024), 9,612 bytes. It is a UART terminal: baud 50 through 921600, port `$9Fxx`, RTS/CTS or XON/XOFF, ANSI, ASCII, or CBM. No file on that card says telnet or Zimodem, and the factory `ROM.BIN` has no terminal. ROMTERM can talk to a modem that is already there. It does not open TCP. The sheet is [wifi-speed-reference.md](wifi-speed-reference.md).

## 20. Queue greetings, SESS LIST, and DROP (2026-12-19)

The greeting is `VDEV1 last=<project> result=<0|1> sub=1 pull=1 del=1 q=1`. `SESS` still answers `OK wait=<n>`.

A connection that arrives while a session is open is queued (depth 2) and, at the next safe point, is sent `BUSY <pos> <n>` once. Safe means the active session is not in a PUT/SINK body, `AT&K0` is not in force, and no `ATT` or other modem command is pending. The waiter stays unauthenticated until it is promoted, then it receives the normal `VDEV1` greeting. A fourth connection is sent `BUSY 0 2` and hung up with `ATH<id>`. If sending `BUSY` fails, the queue and hangup still proceed. `NO CARRIER <id>` removes a queued id so a client that left does not linger.

`SESS LIST` (authenticated) writes one line per slot, then `END`:

    S <slot> <state> <id> <ip|-> <auth> <idle_s> <activity>

Slot 0 is the active session (`active`); slots 1–2 are the queue (`queued`). Queued slots use `-` for ip and idle seconds, auth `0`, and activity `wait`. Slot 0 activity is `auth`, `idle`, `put`, `verify`, `fetch`, `list`, `sink`, or `shot`.

`DROP 1` or `DROP 2` hangs up that waiter, compacts the queue, and answers `OK dropped <slot>`. `DROP 0` or `DROP SELF` answers `OK bye` and ends the caller's session. An empty or out-of-range slot is `ERR no such slot`; a missing or malformed argument is `ERR DROP <slot>|SELF`. The unknown-command help lists `SESS`, `SHOT`, `RESTART`, and `DROP` with the older verbs.

x16push skips leading `BUSY` lines and treats `BUSY 0 2` as a full queue. Host checks: `tools/wifi/q1test.py`. The emulator path is `tools/wifi/devsmoke.sh`.

