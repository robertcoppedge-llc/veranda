# Veranda open notes (branch wifi)

> **Rule:** When a note is addressed (done, fixed, or dropped), move it to closed-notes.md with the date and the PR or commit that closed it. Don't leave done items in open notes.

> Closed notes are in [closed-notes.md](closed-notes.md).

Recorded: 2026-12-12 CST. Owner: Robert Coppedge. This file holds notes that are still open. A note here is NOT
implementation permission: nothing below is built until Robert gives the go.

> **How this file is organized (2026-12-13):** items are grouped by kind of work, so an agent can take one section at a time: architecture, structure and tools catch-up; bug fixes; enhancements to existing features; new features; left-over work; parked or needs a decision; possibly done (with a line of evidence); and done (done items now live in closed-notes.md). Notes are recorded, not permission: nothing here is implemented until Robert gives the go, unless the item itself records his go. Each item keeps its original date or id; section order is the suggested work order.
>
> **Veranda enhancements group:** per Robert (2026-12-13, t1272u) all Veranda work goes to one new Veranda agent. Every item in this file is part of that group, so the group section below holds them all. Pointers to this section exist in the notes of the other X16 repos.

## 1. Veranda enhancements group (new Veranda agent)

### Index

| ID | Source | Status | Note |
|---|---|---|---|
| desktop-icons | Robert, 2026-12-13 | OPEN | Free icons on the desktop (the dock half shipped in PR #8) |
| prg-wrapper | Robert, 2026-12-13 | OPEN | A wrapper for standard PRG apps: the Run dialog still shows the file name |
| card-irq | Kevin, 2026-12-15 | OPEN | Shared card interrupt for status changes. The SD-cache half shipped 2026-12-16 |
| file-over-512k | Robert, 2026-12-15 | RECORDED | Any file over 512 KB: Veranda's transfer limit. Not a go |
| bbs-tool | Robert, 2026-12-19 | OPEN | Implement a BBS tool. Not a go |

### Free icons on the desktop (Robert, 2026-12-13, t1268u/t1272u)

The dock half of this note shipped in PR #8: a pin may be an application or a .PRG from the folder that is open, and clicking a pinned PRG uses the Run path. What is still open is a free icon on the desktop. The desktop still has only the fixed icons (card, printer, trash). The overlay that draws the desktop (overlay 12) has a handful of bytes left, so a free icon wants its own overlay. A plain .PRG still shows the generic program icon.

### Wrapper for standard PRG apps (icons, maybe a window) (Robert, 2026-12-13, t1272u)

- **Still open (2026-12-14).** The format decided for the name is a sidecar `NAME.WRAP` beside the PRG, one line `name=...`. `prg_wrap` in shell/wifiicon.c reads it. The Run dialog does not call it yet. Overlay 17 can grow now (the small icons are record 21), so the dialog hook is no longer blocked on bytes. The directory view does not show a wrapper icon. The program is still a full-screen PRG, not a window. Follow-ons in other repos are not started.
- **Goal:** a wrapper that lets Veranda understand an ordinary X16 PRG app: give it an icon (and a name), and potentially load and show it in a window, instead of the generic PRG icon and the plain "Run?" prompt. The .cvt format (Veranda's native packed app file, GEOS style, program plus icons, runs as a window app) is the existing native route; full-screen games that take over the machine stay PRGs, so the wrapper has to describe them without turning them into window apps. The name format is the sidecar above; the icon and the dialog hook are what remain.
- **Follow-ons once the wrapper exists (do not start before):**
  1. Each X16 app agent (snake-x16, star-trek-x16, aethelgard-x16, rage-rig-x16, enshit-x16, poh-x16 and the others) gets a note in its own open notes to adopt the wrapper.
  2. project-x16 must be able to specify and maintain each app's wrapper parameters (the icon and whatever else the wrapper defines). See the project-x16 note of 2026-12-13.
  3. The icon is a Pixel tool asset (see the pixel-x16 note of 2026-12-13), not drawn on the X16.
  4. Agents need a CLI for setting the Veranda wrapper app config asset (project-x16 note of 2026-12-13; icon verb in pixel-cli).

### Card interrupt (Kevin, 2026-12-15, on the phone with Robert)

Kevin, about the TexElec serial and network card, while he was on the phone. Recorded the same evening. The cache half of this note is done (see closed notes, 2026-12-16). The interrupt is still open. Not permission to build that half.

- The card has a hardware interrupt. Kevin called it shared. He said it will let you know if the card status changes, or something to that effect. He did not name the pin, which status bits it covers, or what the interrupt is shared with.

What the code does today: the serial driver polls the 16C550 from VERA's line interrupt and leaves the UART's own interrupt off (`IER` 0 in `sdk/lib/vrser.s`). On the TexElec card the modem ignores RTS, so the 8 KB ring's flow control does not stop the chip. A late poll still overruns the 16-byte FIFO. This note does not turn that interrupt on.

### Files over 512 KB (Robert, 2026-12-15)

Recorded. Not a go. This is a Veranda transfer limit, for any file over 512 KB. It is not a rule for one program or one reel.

Tonight's push refused WORMHOLE.REL (942,731 bytes) with `ERR too big: 512 KB at most for a file.` That file is only the example that hit the limit.

What the code does today: `MAXFILE` in `apps/dev/main.c` is `0x80000` (512 KB). A PUT larger than that is refused with that error before anything is written. An INSTALL outside 16 bytes to 512 KB is refused with `size: 16 bytes to 512 KB`. A PRG that runs beside Veranda still has its own smaller cap (38,657 bytes).

Ways to handle any such file, when there is a go. Not chosen:

- Raise the transfer limit, if the protocol and the card can take a larger file.
- Split and reassemble as a general transfer: any file, in pieces, put back together on the other side. Streaming or loading in chunks is that same transfer, not a loader for one reel.

### BBS tool (Robert, 2026-12-19, t18u)

Recorded. Not a go. Implement a BBS tool.

What the code does today: Veranda Term is the terminal for Telnet BBSes. It dials through the Wi-Fi modem, shows ANSI, keeps a scrollback, captures text, and downloads with XMODEM. Dex can start Term from a card's host. Where the tool runs, on the X16 or on the laptop, is still open.
