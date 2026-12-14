# Veranda closed notes

These are notes that were addressed (done, fixed, or dropped) and moved out of [open-notes.md](open-notes.md) on 2026-12-13. Original wording and dates are kept. Nothing here is a to-do.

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
