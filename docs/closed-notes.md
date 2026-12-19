# Veranda closed notes

These are notes that were addressed (done, fixed, or dropped) and moved out of [open-notes.md](open-notes.md) on 2026-12-13. Original wording and dates are kept. Nothing here is a to-do.

## Wrapper for standard PRG apps (icons, maybe a window) (Robert, 2026-12-13, t1272u)

Addressed 2026-12-19. The sidecar is `<file>.PRG.WRAP` (`#VERANDA-WRAP 1`), documented in [prg-wrap.md](prg-wrap.md). The Run dialog uses `name=`, and the directory view and dock pins draw a valid sidecar icon, falling back to `*Prg`. Version 1 still launches the PRG full-screen through BASIC; `mode=windowed` is parsed and noted in the dialog. Follow-ons in the other X16 app repositories were already started from Project-X16.

## Dev multi-connection protocol (`q=1`)

Addressed 2026-12-19. The waiting queue from PR #8 now greets with `q=1`, sends `BUSY <pos> <n>` to a waiter and `BUSY 0 2` when the queue is full, and answers `SESS LIST` and `DROP`. `SESS` still answers `OK wait=<n>`. See docs/wifi-phase3-notes.md section 20.

## Caching a PUT while the SD card is written (Kevin, 2026-12-15)

Addressed 2026-12-16 in PR #11 (https://github.com/robertcoppedge-llc/veranda/pull/11). Robert asked for the cache half after the 115200 control file died in the UART FIFO. The shared card interrupt in the same note is still open.

Kevin said writing the SD card could be more clever about caching in memory. He did not describe the cache. Veranda Dev now keeps a PUT in RAM banks (4, or 2, or 1) and writes them only when the next 1024-byte chunk would not fit, or the file ends, and only then sends ACK. The laptop is waiting, so an SD write that holds interrupts off is not dropping bytes that are still arriving. The card read-back CRC-32 stays. 115200 polls on the same 15-step grid as 230400. See docs/wifi-phase3-notes.md, section 8.

## More than one connection at a time to Veranda Dev

Addressed 2026-12-14 in PR #8 (https://github.com/robertcoppedge-llc/veranda/pull/8). A queue, not two sessions at once: Dev still serves one session, the modem holds up to two more, and the next is taken when the session ends. A third is hung up. SESS answers `OK wait=` and the count. D drops the session that is open. PUTs stay one at a time because there is still one session. There is no list of sessions in the Dev window.

**Status:** OPEN, note only. No implementation without Robert's go. Asked by Robert, 2026-12-13 about 1:11 AM CST.

**Today.** Dev serves one connection at a time: a second laptop connection is answered "ATH" (hung up) while one is open.
The Veranda Dev window, x16push, Project X16's panel and its CLI therefore block each other, and a stuck session locked everybody out
(the lock-up of 2026-12-12 night). Done in the PR that adds LIST and FETCH: a session that sends nothing for 90 seconds is dropped, and
a packet whose bytes stop short drops the session at once (see docs/wifi-phase3-notes.md, section 6).

**What the note covers (to decide):**

- **Several sessions at once, or a queue.** A queue is much cheaper: the modem keeps the sockets, Dev serves one session and answers the others
  "BUSY <n>" (or lets them wait without a greeting, up to their patience) and takes the next when the first ends. Real concurrency needs per-session
  state (a receive buffer, a send buffer of 1.9 KB, a file handle, a path): the main RAM margin of Dev is about 690 bytes, so it means moving state to
  RAM banks, and interleaving two sessions' packets through the one modem (each packet has the connection's id, ATC<id> picks the connection to send to).
- **See and drop sessions:** a list in Dev's window (the laptop's address, what it is doing, how long) and a key to drop one; and a STAT-like
  command to list sessions from the laptop, so Project X16 can say "someone else is connected".
- **An idle timeout** (done: 90 s without data, and 2 s without the rest of a started packet; a transfer in progress never counts as idle).
- **How many sockets Zimodem and the card can hold.** Zimodem keeps a table of connections (about 8 in the firmware's source, to be read from the version
  on the card), and the ESP's TCP stack has its own limit (a few listening plus accepted sockets: 4 to 5 on an ESP8266, around 10 on an ESP32); the
  card's firmware must be checked (ATI and a test with several x16push connections). Dev serves one, so even 3 would be enough for the app, the CLI and
  x16push.
- **Do PUTs into the same project need to be serialized?** Yes: two sessions writing the same file name replace each other (FOpen 'w' truncates), the DOS has
  three streams open at most (TOO_MANY_FILES), and a folder being made by one while the other changes into it races. Serialize per project (a lock
  while a PUT is open) or refuse a second PUT with ERR busy; reads (LIST, FETCH) can share, but a FETCH of a file being PUT should be refused.

## Using Veranda remotely from the PC (remote viewing and driving of the desktop)

Addressed 2026-12-14 in PR #8 (https://github.com/robertcoppedge-llc/veranda/pull/8). Approach 1 only: `SHOT` (and `x16push --shot`) sends 128 KB of raw VERA memory after the line `VRAM 131072`. Changed areas, drawing commands, and keyboard or pointer input are not built. They need a faster link and a kernel change.

**Status:** OPEN, note only. No implementation without Robert's go. Asked by Robert, 2026-12-13 about 1:00 AM CST.

**The idea.** See the X16's Veranda desktop in a window on the PC, and drive it there with the PC's mouse and keyboard, over the
network connection Veranda Dev already uses. Rough approaches, cheapest first:

1. **Screenshots on request.** A small program (or a new Dev command) reads VERA's video RAM and the palette and sends them: 640x480 at 4 bits is
   150 KB, 320x240 at 8 bits is 77 KB (tools/vram2png.py already turns a VRAM dump into a picture on the PC side). Dev's link measures about
   1.9 KB/s to the X16 and the other way is similar, so a full picture takes a minute or more: fine for "show me the screen",
   not for driving. Cost: small (days, mostly the VERA read loop and a PC viewer); no change to Veranda itself.
2. **Changed areas only.** Compare with the last picture in a RAM bank, send the changed 8x8 tiles, packed (RLE or LZ). A desktop that sits still costs almost nothing, a
   window opening costs 20 to 60 KB. Cost: medium (bank memory for a second copy, a diff loop on a 6502, about 10 to 30 s per big change).
3. **Drawing commands instead of pixels** (what Veranda is asked to draw: rectangles, text, icons), as a remote display protocol. Small and fast, but needs
   a hook in the kernel's drawing calls and a PC renderer with Veranda's fonts and icons: large, and it touches the kernel.
4. **Input.** Keys and pointer moves from the PC need a way to put events into Veranda's input (a kernel call, or the key and
   pointer vectors); the application API has no such call today. Cost: small to medium, in the kernel.
5. **A faster link** (a higher baud rate than 57600, or a different transport) would help all of the above; the card's UART and Zimodem set the limit.

**Cost summary.** Viewing only (1 or 2): a few days. Driving (2 plus 4): a week or more and a kernel change. Realistic use
needs a link several times faster than today's. Push stays the rule: the X16 never polls; the PC asks for pictures.

## Veranda Dev's one-file limit of 38,657 bytes

Addressed 2026-12-14 in PR #8 (https://github.com/robertcoppedge-llc/veranda/pull/8). Option 1. The limit stays 38,657 (BASIC's area ends at $9EFF). PUT, RUN, and x16push say that a loader PRG under the limit, in the same folder, can load the rest.

**Status:** OPEN, note only. No implementation without Robert's go.

**What the limit is.** A PRG that Veranda Dev runs (x16push --run, Dev's RUN command) must load at $0801 (it starts
with the two address bytes 01 08 and a BASIC line such as `10 SYS2061`) and be at most 38,657 bytes, the two address
bytes included. x16push refuses a bigger PRG before sending anything, and Veranda Dev refuses it again on the X16
(PUT and RUN). Other files are not limited this way: Dev takes any file up to 512 KB (MAXFILE), so data files,
overlays and a loader PRG can be pushed with the project folder.

**Why it exists.** Dev runs a program the way the desktop's own "Run GAME.PRG?" does (shell/prg.c, `ToBASIC(cmd,
TOBASIC_KEEP)`): Veranda stays resident, BASIC gets `LOAD"NAME",8` and `RUN`, and when BASIC shows READY again RBOOT
brings Veranda (and Dev, through START.REQ) back. BASIC's LOAD puts a PRG into the BASIC program area, which runs from
$0801 up to $9EFF ($9F00 and up is the I/O page). That gives 0x9F00 - 0x0801 + 2 = 38,657 bytes (shell/prg.c, MAXPRG).
Veranda itself is kept in the RAM banks above BASIC's (banks 44 to 63 on 512 KB, 236 to 255 on 2 MB), so those banks
are not available to the program either (RAM banks 1 to 43 on 512 KB, 1 to 235 on 2 MB).

**Games near it** (sizes from the builds of 2026-12-12):

| Game | PRG | Bytes | Room under 38,657 |
|---|---|---|---|
| Rage Rig | RAGERIG.PRG | 37,547 | 1,110 (about 3 percent): the next feature may not fit |
| Enshit | ENSHIT.PRG | 32,083 | 6,574 |
| Lode Runner | lode_runner.prg | 28,894 | 9,763 |
| Aethelgard | AETHEL.PRG | 27,002 | 11,655 (and it uses banks 46 to 63, which clash with Veranda on 512 KB) |
| POH | POH.PRG | 13,485 | well under |
| Snake | SNAKE.PRG | 12,686 | well under |

**Options for lifting it** (none built; each needs Robert's pick):

1. **Loader PRG plus data files (works today, no change to Dev).** A small PRG under the limit loads the rest of the
   game from files in the pushed folder, into banked RAM or overlays, and jumps to it. The x16-lib already has
   bank loading; the cost is that each game needs the split. Push the whole folder (needs the subfolder support).
2. **Dev hands off to the KERNAL loader.** Instead of BASIC's `LOAD`, Dev (or a stub it leaves in banked RAM at $BF00,
   as the EXEC script is now) calls the KERNAL's LOAD (SETLFS, SETNAM, LOAD at $FFD5) with a target address and RAM
   bank, so a program can be loaded somewhere other than $0801-$9EFF. Code above $9EFF cannot run in place: it has
   to live in banked RAM at $A000-$BFFF and be called with the bank switched, so the program must be built for it.
3. **Chained loads.** The first PRG (under the limit) ends by loading and starting the next PRG or overlay from the
   same /DEV/<project>/ folder (BASIC's `LOAD` and `RUN` from inside the program, or KERNAL LOAD with a new
   start address). Dev would need to leave the project folder as the current folder and keep the program's way back
   to BASIC intact.
4. **Load into banked RAM, then run from there.** Dev (or the loader) reads a bigger image with KERNAL LOAD into RAM
   banks 1 to 43 (512 KB) or 1 to 235 (2 MB), a small trampoline copies or maps it, and the game runs banked. This
   is the largest change: banks used must stay out of Veranda's (44 to 63 on 512 KB), which matches Robert's rule
   that X16 apps stay out of Veranda's banks. Games that already use banks above 43 (Aethelgard: 46 to 63) would
   have to move them on a 512 KB machine, or accept that Veranda reloads after the game.
5. **Raise the number only if the memory map allows it.** The limit follows BASIC's area up to $9EFF, so it cannot
   be raised by Dev alone; options 2 to 4 above are the ones that change what is loaded.

**Open questions for Robert:** which game goes first (Rage Rig has the least room), whether the split should be
standard in the x16-lib build scripts, and whether the 512 KB case is worth a different path than 2 MB.

**Where the limit lives (for whoever implements it):** apps/dev/main.c (MAXPRG, c_put, c_run), tools/wifi/x16push.py
(MAXPRG, --no-size-check for tests), shell/prg.c (MAXPRG), docs/wifi-phase3-notes.md and docs/wifi-x16push-howto.md.

## Generic launcher fix: PRGs that cold-start BASIC never get Veranda's return (Robert, 2026-12-13, t1268u-t1274u)

Addressed 2026-12-14 in PR #8 (https://github.com/robertcoppedge-llc/veranda/pull/8). The launcher writes a return AUTOBOOT.X16 in the program's folder for that launch (the same tokenized `10 DOS"CD:/VERANDA":BOOT` as the boot stub), saves an existing AUTOBOOT.X16 as AUTOBOOT.VRA, and records the folder in /VERANDA/.SYSTEM/COLD.DIR. The next desktop start puts the folder's file back. The card root is skipped. No per-game AUTOBOOT is written by hand.

- **Problem:** when Veranda launches a PRG it queues the return-to-Veranda lines in `shell/prg.c` right after the app's run line. An app that quits cleanly to `READY.` (the x16-lib `sys_exit_clean` standard) gets them and comes back by itself. An app that cold-starts BASIC (Brixx, Invaderz) never reaches `READY.` with those lines pending, so Veranda does not come back. If the app's folder holds an `AUTOBOOT.X16` (Brixx's was `LOAD "BRIXX.PRG"`), the cold start runs it and the app relaunches: Robert was stuck in that loop on 2026-12-13 until he pressed Reset.
- **Stopgap on the board (2026-12-13):** the game autoboots were deleted, then a one-line return AUTOBOOT.X16 was put in the game folders under /DEV: `10 DOS"CD:/VERANDA":LOAD"RBOOT",8`. It was in BRIXX, INVADERZ, ROCKRUN, TETRADS and X16MINES. Not yet confirmed on the board by Robert (he was asked to launch Brixx and quit it). Veranda's own AUTOBOOT.X16 at the card root stays.
- **Proper fix:** make the launcher catch a cold start itself (for example by leaving something that survives a cold start, or running the app through a stub that comes back), so no per-folder AUTOBOOT.X16 is needed.
- **Why SYS 35328 vs the long form:** `SYS 35328` ($8A00) jumps to the stub Veranda leaves in RAM; the long form `DOS"CD:/VERANDA"`, `LOAD"RBOOT"`, `RUN` reloads Veranda from the card if a program overwrote that stub. The stopgap uses the safer form.

## Add and remove app shortcuts on the desktop and the quick-launch dock (Robert, 2026-12-13, t1268u/t1272u)

Addressed in part 2026-12-14 in PR #8 (https://github.com/robertcoppedge-llc/veranda/pull/8). The dock half: Options > Pin accepts an application or a .PRG from the folder that is open, and clicking that pin uses the Run path. Free icons on the desktop are still open (docs/open-notes.md, desktop-icons). The file-view overlay has no room for them.

- **Today:** the desktop has only the fixed icons (card, printer, trash); there are no free desktop icons. The dock holds up to 10 programs. Pin by dragging onto the dock, Options > Pin to the dock, or Options > Preferences > Dock > Add. That Add list only shows programs under /VERANDA/APPS.
- **Wanted:** add and remove shortcuts to apps on the desktop and on the quick-launch dock, for programs anywhere on the card, not just /VERANDA/APPS.
- Only .cvt apps can carry their own icon today (a 32x32 picture drawn in Pixel Editor on the X16: File > New icon, then File > Icons to a program); a plain .PRG shows the generic program icon. See the wrapper item below.

## Creating folders (Robert, 2026-12-13, t1268u/t1272u)

Addressed 2026-12-14 in PR #8 (https://github.com/robertcoppedge-llc/veranda/pull/8). File > New folder makes Folder 1, Folder 2, and so on in the front window, then the existing Rename. A folder made under /VERANDA/APPS stays an ordinary folder. The Programs menu keeps its eight built-in categories; overlay 19 has no room for a ninth.

- **Today:** the File menu has no New folder item. A folder can be made in Veranda Console with `MD name`, or with New folder in the Open/Save box.
- **Wanted:** a way to create folders (groups) from the desktop and file windows.
- A new folder under /VERANDA/APPS does not appear in the Programs menu, because that menu only reads its eight built-in category folders. Decide whether Programs should list user-made groups.

## Veranda's return path after games that keep banks 44-63 on a 512 KB machine (Robert, 2026-12-12)

Addressed 2026-12-14 in PR #8 (https://github.com/robertcoppedge-llc/veranda/pull/8). Already in the tree: loader/rboot.s checks the RB signature and descriptor CRC and calls RCore (kernel/t/reentry.s), which CRC-checks the resident image and each copied kernel bank. If that copy is damaged, RBOOT loads VERANDA.PRG from the card. No new code.

- Robert's 512 KB exceptions: Star Trek X16 keeps banks 44-63 and Aethelgard keeps banks 46-63, so on a 512 KB machine Veranda cannot stay resident and must reload after those games. On 2 MB there is no clash.
- Veranda's return path must check whether its banks survived, and reload itself from the card if not. (Rule: global AGENTS.md line 81, "Stay out of Veranda's banks"; Veranda's banks are 236-255 on 2 MB and 44-63 on 512 KB.)

## Veranda Dev cannot restart itself after it installs a new Veranda Dev

Addressed 2026-12-14 in PR #7 (https://github.com/robertcoppedge-llc/veranda/pull/7).

**Status:** OPEN, note only. Found 2026-12-12 9:17 PM CST on the real board (192.168.4.49).

**The gap.** x16push --install put the new Veranda Dev.cvt (27,232 bytes, sub=1, CRC-32 72b53a78) into VERANDA/APPS/Internet,
checked on the card, but the Dev that did the install is still the old one in RAM: its greeting afterwards is still
"VDEV1 last=- result=0" with no sub=1. The new file only runs once Veranda Dev is closed and opened again by hand (Q
on the X16, then Internet > Veranda Dev), which needs someone at the board. Nothing was worked around.

**Proposed fix (small).** When an INSTALL replaces Veranda Dev.cvt itself, Dev answers OK, then does what it does after RUN:
writes START.REQ for itself and leaves to the desktop (hang up, ATZ, close the listener), so the desktop opens the new
Veranda Dev; x16push waits for the greeting again and prints it (with sub=1) to confirm. A plain RESTART command
(same path, no install) is the same few lines and also lets the laptop recover a Dev after a settings change.

## Veranda Dev: drop the paired laptop address automatically (2026-12-13)

Addressed 2026-12-14 in PR #6 (https://github.com/robertcoppedge-llc/veranda/pull/6).

Robert's ask: Dev pairs with the first laptop's IP and keeps it, so when DHCP moves the laptop (4.50 to 4.52 on 2026-12-13) Dev rejects it until the address is cleared by hand with L. Residential addresses are dynamic, so Dev must not keep a list of IPs. When the paired laptop can't reach it (for example a rejected connection from a new home address that gives the right token), Dev should drop the old address and re-pair, relying on the token. Not implemented; waits for Robert's go. (AI-assisted)

**Robert's follow-up (t1271u, 2026-12-13):** the machine should drop IP addresses automatically if it can't reconnect. Don't keep a list of IPs, since most residential internet has dynamic IPs. In practice: Dev drops the paired address on its own when that laptop can't reach it, and re-pairs on the token.

## A Wi-Fi icon in Veranda's status bar

Addressed 2026-12-14 in PR #4 (https://github.com/robertcoppedge-llc/veranda/pull/4).

**Status:** OPEN, note only. No implementation without Robert's go. Asked by Robert, 2026-12-13 about 1:00 AM CST.

**The idea.** The status bar at the top of the screen shows a Wi-Fi icon: connected or disconnected. Hovering over it shows the
network name (SSID) it is connected to; clicking it opens the Wi-Fi configuration (Veranda Wi-Fi).

**Notes for whoever builds it.** The state comes from the modem (Zimodem: ATW and ATI answer with the network and the address). The
X16 does not poll by default, so the icon is refreshed at start, after Veranda Wi-Fi has joined or left a network, and when
the icon is hovered or clicked, not on a timer. The modem is a serial device shared with whichever program has it open (Veranda
Dev, Term, Update): the shell has to ask only when no program has it open, or keep the last answer. Check first whether Veranda's
status bar has room, hover text (tooltips) and a click handler for an icon; if not, those are the real cost.

> **Rule:** When a note is addressed (done, fixed, or dropped), move it to closed-notes.md with the date and the PR or commit that closed it. Don't leave done items in open notes.
