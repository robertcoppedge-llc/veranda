# Veranda open notes (branch wifi)

Recorded: 2026-12-12 CST. Owner: Robert Coppedge. This file holds notes that are still open. A note here is NOT
implementation permission: nothing below is built until Robert gives the go.

## Index

| ID | Source | Status | Note |
|---|---|---|---|
| dev-prg-limit | Robert, 2026-12-12 8:55 PM CST | OPEN (note only) | Veranda Dev's one-file limit of 38,657 bytes |
| dev-self-install | found 2026-12-12 9:17 PM CST | OPEN (note only) | Veranda Dev cannot restart itself after it installs a new Veranda Dev |

## Veranda Dev's one-file limit of 38,657 bytes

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

## Veranda Dev cannot restart itself after it installs a new Veranda Dev

**Status:** OPEN, note only. Found 2026-12-12 9:17 PM CST on the real board (192.168.4.49).

**The gap.** x16push --install put the new Veranda Dev.cvt (27,232 bytes, sub=1, CRC-32 72b53a78) into VERANDA/APPS/Internet,
checked on the card, but the Dev that did the install is still the old one in RAM: its greeting afterwards is still
"VDEV1 last=- result=0" with no sub=1. The new file only runs once Veranda Dev is closed and opened again by hand (Q
on the X16, then Internet > Veranda Dev), which needs someone at the board. Nothing was worked around.

**Proposed fix (small).** When an INSTALL replaces Veranda Dev.cvt itself, Dev answers OK, then does what it does after RUN:
writes START.REQ for itself and leaves to the desktop (hang up, ATZ, close the listener), so the desktop opens the new
Veranda Dev; x16push waits for the greeting again and prints it (with sub=1) to confirm. A plain RESTART command
(same path, no install) is the same few lines and also lets the laptop recover a Dev after a settings change.
