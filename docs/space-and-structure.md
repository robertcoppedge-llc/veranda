# Veranda space, and ways to restructure it

Recorded 2026-12-14. Section 1 is the picture after the stack shrink and the icon move. The assembly and library options in sections 2–5 stay notes: they are not scheduled.

## 1. What is tight

The desktop is out of low RAM. On a 512 KB machine the kernel keeps 20 banks (160 KB) at the top: 10 kernel banks (`KERNEL_BANKS`), 9 pristine copies (`KCOPY_BANKS`, banks G through W), and the return bank under those (`RB_BELOW`). The shell then holds 16 code overlays (128 KB) while the desktop is up. Applications still get a normal pool (banks 1–43 on 512 KB). The 2 MB machine has the same low-RAM ceilings; only the bank pool is larger.

Several overlays are still full to the last few bytes. Main RAM and the file view are not.

| Place | In use through | Left |
|---|---|---|
| Shell main RAM, under a 512-byte stack (`$8600`–`$87FF`) | `$8108` | **about 1,270 bytes** |
| Shell overlay 17, the file view (icons are record 21 now) | `$B0FD` | **about 3,840 bytes** |
| Shell overlay 4 | `$BFFD` | **2 bytes** |
| Shell overlay 1, windows | `$BFFB` | **4 bytes** |
| Shell overlay 11 | `$BFFA` | **5 bytes** |
| Shell overlay 9 | `$BFF8` | **7 bytes** |
| Shell overlay 12, the desktop look | `$BFF2` | **13 bytes** |
| Shell overlay 19, the Programs menu | `$BFEC` | **19 bytes** |
| Shell overlay 20, the Wi-Fi icon | `$B507` | **2,808 bytes** |
| Dev main RAM, under a 512-byte stack (`$8600`–`$87FF`) | `$8579` | **134 bytes** |
| Dev overlay 1 | `$B526` | **2,777 bytes** |

`SHELL.cvt` is 177,038 bytes on the card. That file size is not the constraint.

Main RAM is `$0801` up to the C stack. The shell links with `__STACKSIZE__` `$0200` (`shell/Makefile`), the same 512 bytes Dev uses, so the program may run to `$85FF`. Before this, the 2 KB default ended the program at `$7FFF` and left 12 bytes.

The small icons past record 15 (21 of them) are record 21, bank `bSm2`. They used to be packed after `prg.c`, and `mkicons3` refused to let overlay 17 pass byte 4352. `tools/mkicons3.py tail` writes `icons3e.bin`. Overlay 17's code still ends near `$B0FD`; the rest of that bank is free.

The C stack was measured by painting it with `$A5` at the start of `main` and logging `SHELL CSTACK` when a deeper call appeared (`cstack_note`). The top 128 bytes are the frame that does the painting, so they count as used even when the paint is untouched. On the icon smoke: desktop start reported 128 (nothing entered the paint), and the run that joins the network after the desktop is up reported 148. The paths that boot the desktop, draw it, hover and click the Wi-Fi icon, and follow a later join stayed under 148 bytes. The stack is 512. File and dialog buffers in the shell are static, not on this stack. A path this smoke does not walk (a long chain of menu dialogs) is the remaining margin, about 360 bytes.

Overlay 12 (the desktop look) and overlay 19 (the Programs menu) are still nearly full. A free desktop icon or a ninth Programs category still wants its own overlay. New shell code can live in main RAM again, or in overlay 17, or in overlay 20. New Dev code still belongs in Dev's overlay: Dev's main RAM has 134 bytes left.

## 2. What is already assembly

The shell is C with a graphics and inner-loop layer already in assembly. That split is the starting point for any larger one.

| File | Lives in | What it does |
|---|---|---|
| `shell/clip.s` | resident | Clip test, `look_rect`, decimal. Every overlay calls it. |
| `shell/sort.s` | resident | Directory sort. The C version was about 10,000 cycles an entry. |
| `shell/wallmap.s` | resident | Wallpaper tiles and map up to VERA. It maps picture banks, which an overlay at `$A000` cannot. |
| `shell/cmove.s` | overlay 7 | Move a window's colour-map cards with it. |
| `shell/gui.s`, `shell/guiart.s` | overlay 11 | Colour icons, rounded corners, title band, composed cards. |
| `shell/ghost.s` | overlay 16 | The drag ghost as a VERA sprite, composed from the screen. |
| `shell/tiles.c` | overlay 10 | Still C. Composes a 32×32 tile into `tileBuf` and hands it to `WBitmapUp`. |
| `shell/look.c`, `shell/look3.c`, `shell/chrome.c`, `shell/win.c` | their overlays | Still C. Decide what to draw, then call the kernel or `gui.s`. |

The kernel side of drawing is already assembly behind the jump table at `$8800` (`ColorRect`, `WBitmapUp`, the clip rectangle, menus, dialogs). The shell calls that. It also draws beside it, because the colour map, the tile pool, and the composed corners are desktop-specific.

## 3. How x16-lib already layers C and assembly

x16-lib (`D:\Vintage\src\x16-lib-poc`) is the game library. Its own rule, in `docs/x16-asm-and-vhook.md`, is the twin model:

- C lands first and is the reference. The assembly twin exports the same symbol and the same calling convention. If they disagree, the assembly is wrong until proven otherwise.
- One switch per program, plus a per-unit override, so a failing twin can be swapped back to C.
- Convert only a routine that is called often enough to matter, and only after its API has stopped changing. Measure bytes and time. One routine at a time.
- Assembly that runs in an IRQ has no C twin, because it cannot be C.

The lib's own layers (`docs/x16-lib/02-architecture.md`) are a useful picture of a boundary, and a warning about what not to link into the desktop:

| Layer | Role | Examples |
|---|---|---|
| L0 | Registers, no tables | `vera_addr16`, `vera_rw`, `vera_vblank` |
| L1 | Primitives, no 32-bit helpers | `vera_fill` (39 bytes), `vram_upload` (51), `bank_peek`, `gfx_px` |
| L2–L3 | Services and scenes | tile maps, sprites, entities, file-to-bank load, raycast |

L0 and L1 are the shape of a low assembly layer. L2 and L3 are game services. They own the machine: they set `DC_VIDEO`, they wait on vblank, they load banks for a PRG that is not Veranda. The desktop already owns VERA through the kernel. Linking `libx16` into the shell would put a second graphics stack under the jump table, and the 32-bit address helpers the lib still uses in places are the same cc65 tax the shell is out of room for.

Where x16-lib does belong:

- A PRG that Veranda launches and that takes the machine (the games, a loader under the 38,657-byte line) keeps using x16-lib. That is the path already written down for a program that does not fit in BASIC's area.
- The twin *process* is worth copying for Veranda's own hot routines: a C reference, an asm file beside it, the same symbol, a way to build either one.
- A few L0/L1 units are small enough to study (`vera_fill`, `vram_upload`, `bank_copy`). They are not a drop-in for `ColorRect`. Anything that also pulls `x16_init` or sprite pools does not come in.

## 4. Where a C / assembly boundary can sit

The readable half is OS state: which window is front, the path, the pin list, the menu action, the Wi-Fi state machine, Dev's protocol, dialog text, what a click means. The tight half is a repeated write to VERA or to the colour map: one card, one tile, one blit, one glyph, one row moved.

Six ways to draw that line. They stack. The later ones do not replace the earlier ones.

### Option 1. Twin a function, leave the caller in C

The boundary is one function. `look_rect`, the inner loop of `gui_icon`, the 32×32 blit inside `tiles.c`, and the row copy in `cmove.s` each keep a C body and gain an assembly body with the same name. Callers do not change. A build flag, or a single file in the link list, picks the body. This is x16-lib's model applied to the shell.

This is the smallest step, and it is how a routine gets proven before anything else moves. It saves bytes where cc65 spends them on a helper call inside a loop. It does not, by itself, move data out of the 12 bytes of main RAM, and it does not move the icons off overlay 17.

Good first twins, because they are already isolated or already hurt: the tile blit in `tiles.c`, the per-card loop in `look3.c`, and any new fill that would otherwise be a C `for` over `WBitmapUp`. `sort.s`, `cmove.s`, `gui.s`, and `ghost.s` are the pattern already in the tree; they have no C twin left to swap back to, which is the one thing this option would add for the next conversion.

### Option 2. Assembly below the card, C above the window

The boundary is a card or a tile, not a function someone happened to speed up.

Assembly owns a write the size of one card, one tile, or one rectangle: set the VERA address, fill, blit a row, move colour-map entries, compose a corner onto a wallpaper tile, shift an 11×11 glyph into three cards. It takes coordinates and a colour or a pointer. It does not know what a window is.

C owns the decision: which window, which rectangle is dirty, which icon, which menu item, the path, the pin, the connection state. `chrome.c` deciding "this is the title band" and calling `gui_win` is this boundary already. `win.c` would split the same way: the dirty-rectangle list stays C, the per-card paint goes to the assembly side. `dir.c` stays C for the directory line and calls the tile layer to draw the glyph.

This matches the layering asked for: low assembly for graphics, C for the OS interface, the logic, the state, and the configuration. The include surface can be one small header (`card`, `tile`, `blit`, `glyph`) included by the overlays, with the bodies in resident assembly so every overlay can call them without mapping a second bank. `clip.s` is already that resident surface.

### Option 3. The kernel jump table is the only graphics assembly

Push the tight drawing down into the kernel banks (G and G2 for pixels, U for menus and icons) and leave the shell entirely in C. Apps and the desktop then share one blit. The boundary is the jump table that already exists at `$8800`.

This is the right home for a primitive more than one program needs (a clipped colour-map move, a 4 bpp tile upload). It is the wrong home for the desktop's composed corners and its tile pool: those are shell policy, and putting them in the kernel makes every application carry them. The kernel banks are also a fixed set of 10, with bank X the spare, so a new kernel routine spends the same kind of budget the shell is spending now. A kernel change is a release of `VERANDA.PRG` and `VERANDA.SYS` together, which is a larger step than a shell overlay.

Use this option when a routine has a caller outside the shell. Keep option 2 for everything that is the desktop's look.

### Option 4. Resident assembly and data, C in the overlays

This one is about where bytes live, and it is the option that addresses section 1.

Main RAM has to hold whatever is visible while an overlay is mapped at `$A000`: the window table, the path buffers, the menu strings the kernel reads, and any routine every overlay calls. That resident set wants to be assembly plus plain data, because cc65's prologue is the expensive part and because the stack sits on top of it. Everything that can stand to be mapped — file policy, menus' actions, Wi-Fi, the Run dialog — stays C in an overlay, which is an 8 KB bank of its own.

The boundary is "must be reachable with some other bank at `$A000`" versus "runs only while its own overlay is in". `clip.s`, `sort.s`, and `wallmap.s` are already on the resident side for that reason (`wallmap.s` says an overlay cannot map the picture banks). `wifiicon.c` holding the new folder and pin code is the opposite pressure: overlay 20 had room and overlay 17 did not, so logic moved to a bank that had nothing to do with folders. Option 4 would give that logic its own overlay instead of borrowing the icon's.

Combined with section 2 (a shorter stack, icons off overlay 17), this is the restructuring that makes the 12 bytes stop being the blocker. A language rewrite that leaves the resident C in place does not.

### Option 5. Twin the whole shell into assembly

Rewrite `shell/*.c` as assembly, keep the kernel, keep the file formats. Assembly is denser than the cc65 output, so the resident code could shrink by a noticeable fraction of its 18 KB of `CODE` and the 12-byte crisis would ease. The overlay ceilings that are full of content (the desktop look, the Programs menu, the icon pack in overlay 17) shrink only as much as the compiler tax inside them, which is real in the inner loops and small in the straight-line menu code.

The cost is the readability this note is trying to keep. x16-lib's own measurement on two games was that most of the size was a handful of C habits (wide structs, 32-bit math, many-argument calls), and that turning the optimiser up made the programs larger. A whole-shell twin is a one-way door: there is no C left to swap back to when a screen locks up. It also does not create the second graphics stack or the shared library below; it only changes the language of the OS logic.

Treat this as the upper bound, not the plan. Option 1 and option 2 capture the part of it that pays for itself.

### Option 6. A library in between, fed by both sides

Two directions, and they should stay separate.

**Games keep x16-lib.** Veranda launches the PRG and gets the machine back through `RBOOT`. The loader that carries a program past 38,657 bytes is an x16-lib program (bank load, file to a bank, jump), not a Veranda overlay. Nothing in that path requires the desktop to link the game library.

**New units go the other way only when they do not mention a window.** Worth lifting out of Veranda, as a C body plus an assembly twin, in the x16-lib style:

| Technique in Veranda | Could be a shared unit | Stays in Veranda |
|---|---|---|
| CRC of a memory block (`RCore`'s bank check) | yes, no types of ours | the decision to reload `VERANDA.PRG` |
| A VERA row move with increment and decrement (`cmove.s`) | yes, if the addresses are arguments | knowing which window moved |
| Composing a 4 bpp tile into a buffer (`tiles.c`, `gui.s`) | the compose loop | the tile pool and palette row 13 |
| Clip-rectangle test (`clip.s`) | the test | the kernel's clip margins |
| `XCALL` into a banked overlay | the bank switch and call | the shell's overlay numbers |
| Menus, paths, pins, Dev's protocol | no | the whole of it |

A shared unit lives naturally as a new x16-lib module only if it obeys that lib's rules: no 32-bit helper at L0/L1, a C reference, an assembly twin, a parity check, and no call into Veranda. A unit that needs `veranda.inc` and the registers `r0`–`r15` is a Veranda resident routine, not an x16-lib module. Forcing it into the game archive would make every game carry a desktop calling convention it does not use.

So the library work is a small set of new L0/L1 units extracted from techniques the desktop already paid for, plus the games continuing to take the machine over. It is not a way to implement the shell.

## 5. A boundary that can be built in pieces

If one line has to be chosen before any of this is built, it is option 2 for the language and option 4 for the placement.

- Below the line, resident assembly: clip test, one-card and one-tile draw, colour-map row move, glyph, blit. C callers pass coordinates. Each new routine gets a C twin first (option 1) so it can be swapped back.
- Above the line, C in overlays: windows, files, menus, pins, launch, Wi-Fi, configuration. A new feature that does not draw gets a new overlay or overlay 20, and a stub in main RAM of a few bytes.
- The kernel jump table gains a routine only when an application needs the same pixels (option 3).
- x16-lib stays the library of programs that take the machine. New shared units are the ones in the left column of the table in option 6, and they follow that lib's twin rule.
- The whole-shell assembly twin (option 5) stays off the list unless a measured resident routine cannot be made to fit by the stack shrink and the twins.

The stack shrink and the icon move in section 1 are what removed the 12-byte hunt. The options above stay a personal project: they are not the next change.
