# Veranda closed notes

These are notes that were addressed (done, fixed, or dropped) and moved out of [open-notes.md](open-notes.md) on 2026-12-13. Original wording and dates are kept. Nothing here is a to-do.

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
