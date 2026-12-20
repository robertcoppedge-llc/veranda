#!/usr/bin/env python3
"""Build /VERANDA/HELP/GUIDE.VHP: Veranda's illustrated, paged help guide.

Usage:
  tools/mkguide.py <out-file>
  tools/mkguide.py --check
"""
import os
import struct
import sys

# Palette indices matching sdk/include/theme.h
PAPER, INK, CHROME, SIDEBAR, SELECT, TITLE = 0, 1, 2, 3, 4, 5
YELLOW, RED, GREEN, PURPLE, ORANGE, CYAN = 6, 7, 8, 9, 10, 11
SKY, SKY2, SAGE, DUSK = 12, 13, 14, 15

# Opcodes matching apps/help/guide.h
OP_END = 0x00
OP_HEAD = 0x01
OP_TEXT = 0x02
OP_KEYROW = 0x03
OP_BOX = 0x04
OP_HLINE = 0x05
OP_VLINE = 0x06
OP_BADGE = 0x07
OP_ICON = 0x08
OP_CALLOUT = 0x09

# Icon IDs matching apps/help/guide.h
IC_DESKTOP, IC_FOLDER, IC_WRAP, IC_APPS = 0, 1, 2, 3
IC_WIFI, IC_KEYS, IC_TRASH, IC_X16 = 4, 5, 6, 7

BODY_TOP = 48
BODY_BOT = 463
MAX_PAGE_BYTES = 1536


def _b(s, maxlen=None):
    raw = s.encode("ascii")
    if maxlen is not None and len(raw) > maxlen:
        raise ValueError(f"text too long ({len(raw)} > {maxlen}): {s!r}")
    return raw


class PageBuilder:
    def __init__(self, topic_id, page_in_topic, pages_in_topic, title):
        self.title = title
        self.buf = bytearray()
        t = _b(title, 31)
        self.buf += struct.pack("<BBB", topic_id, page_in_topic, pages_in_topic)
        self.buf += t + b"\x00" * (32 - len(t))

    def head(self, y, color, text):
        assert BODY_TOP <= y <= BODY_BOT - 16, f"head y out of bounds: {y}"
        t = _b(text, 76)
        self.buf += struct.pack("<BHBB", OP_HEAD, y, color, len(t)) + t
        return self

    def text(self, x, y, text, bold=False, bullet=False):
        assert 0 <= x <= 620 and BODY_TOP <= y <= BODY_BOT - 14, f"text pos out of bounds: {x},{y}"
        t = _b(text, 92)
        flags = (1 if bold else 0) | (2 if bullet else 0)
        self.buf += struct.pack("<BHHBB", OP_TEXT, x, y, flags, len(t)) + t
        return self

    def keyrow(self, y, key, desc):
        assert BODY_TOP <= y <= BODY_BOT - 16, f"keyrow y out of bounds: {y}"
        k = _b(key, 24)
        d = _b(desc, 72)
        self.buf += struct.pack("<BHB", OP_KEYROW, y, len(k)) + k + struct.pack("<B", len(d)) + d
        return self

    def box(self, cx, cy, cw, ch, color, title="", frame=True, shadow=False, titlebar=False):
        assert 0 <= cx < 80 and cx + cw <= 80, f"box x out of bounds: {cx}+{cw}"
        assert 6 <= cy < 58 and cy + ch <= 58, f"box y out of bounds: {cy}+{ch}"
        t = _b(title, 92)
        flags = (1 if frame else 0) | (2 if shadow else 0) | (4 if titlebar else 0)
        self.buf += struct.pack("<BBBBBBBB", OP_BOX, cx, cy, cw, ch, color, flags, len(t)) + t
        return self

    def hline(self, x0, x1, y, style=0):
        assert 0 <= x0 < x1 <= 639 and BODY_TOP <= y <= BODY_BOT
        self.buf += struct.pack("<BHHHB", OP_HLINE, x0, x1, y, style)
        return self

    def vline(self, x, y0, y1, style=0):
        assert 0 <= x <= 639 and BODY_TOP <= y0 < y1 <= BODY_BOT
        self.buf += struct.pack("<BHHHB", OP_VLINE, x, y0, y1, style)
        return self

    def badge(self, cx, cy, cw, color, text):
        assert 0 <= cx < 80 and cx + cw <= 80 and 6 <= cy <= 56
        t = _b(text, 32)
        self.buf += struct.pack("<BBBBBB", OP_BADGE, cx, cy, cw, color, len(t)) + t
        return self

    def icon(self, cx, cy, icon_id, label=""):
        assert 0 <= cx <= 76 and 6 <= cy <= 52
        t = _b(label, 20)
        self.buf += struct.pack("<BBBBB", OP_ICON, cx, cy, icon_id, len(t)) + t
        return self

    def callout(self, cy, ch, color, title, body):
        assert 6 <= cy and cy + ch <= 58
        t = _b(title, 56)
        b = _b(body, 90)
        self.buf += struct.pack("<BBBBB", OP_CALLOUT, cy, ch, color, len(t)) + t + struct.pack("<B", len(b)) + b
        return self

    def finish(self):
        self.buf.append(OP_END)
        if len(self.buf) > MAX_PAGE_BYTES:
            raise ValueError(f"page {self.title!r} too large: {len(self.buf)} > {MAX_PAGE_BYTES}")
        return bytes(self.buf)


def build_guide():
    topics = [
        ("Overview & Desktop", "Desktop & UI", CYAN, IC_DESKTOP),
        ("Files & Folders", "Organizing", GREEN, IC_FOLDER),
        ("Apps & .PRG.WRAP", "Wrappers", YELLOW, IC_WRAP),
        ("Built-in Apps", "App Suite", SKY2, IC_APPS),
        ("Wi-Fi & Veranda Dev", "Networking", PURPLE, IC_WIFI),
        ("Shortcuts & Tips", "Quick Ref", ORANGE, IC_KEYS),
    ]

    pages = []

    def add_page(tid, pin, ptot, title):
        pb = PageBuilder(tid, pin, ptot, title)
        pages.append((tid, pb))
        return pb

    # ---------------- TOPIC 0: Overview & Desktop (3 pages) ----------------
    p = add_page(0, 1, 3, "Desktop Layout")
    p.head(56, CYAN, "Welcome to Veranda for Commander X16")
    p.text(16, 80, "Veranda is a graphical desktop for the Commander X16 with windows, a menu bar,")
    p.text(16, 96, "a dock, colour icons, and native apps alongside plain X16 BASIC .PRG programs.")
    # Visual desktop layout diagram (card rows 15..44)
    p.box(3, 15, 74, 29, SAGE, "", frame=True, shadow=True)
    p.box(3, 15, 74, 2, CHROME, "Menu Bar: Veranda  File  View  Disk  Select  Page  Options  Help   [Wi-Fi][Vol][Clock]", frame=True)
    p.box(6, 19, 46, 19, PAPER, "Folder Window (Sidebar + Icons + Scrollbar)", frame=True, shadow=True, titlebar=True)
    p.box(7, 23, 11, 14, SIDEBAR, "Places", frame=True)
    p.text(64, 208, "Veranda")
    p.text(64, 224, "Apps")
    p.text(64, 240, "Docs")
    p.text(64, 256, "Card")
    p.icon(21, 24, IC_FOLDER, "Docs")
    p.icon(30, 24, IC_APPS, "Apps")
    p.icon(39, 24, IC_WRAP, "Snake")
    p.box(58, 19, 16, 18, SAGE, "Desktop Icons", frame=False)
    p.icon(63, 22, IC_X16, "Card")
    p.icon(63, 29, IC_TRASH, "Trash")
    p.box(16, 40, 48, 3, CHROME, "Dock: Pinned Apps & Programs Put Aside (Alt+Tab)", frame=True)
    p.callout(46, 9, YELLOW, "Tip: Navigating Help",
              "Use Prev/Next or Left/Right keys to turn pages, and Contents or Home for the TOC.")

    p = add_page(0, 2, 3, "Windows, Dock & Menus")
    p.head(56, CYAN, "Menus, Windows & the Dock")
    p.text(16, 84, "Main Menu Bar", bold=True)
    p.text(24, 102, "Veranda: Programs by category, Recent items, Desk accessories, Help, Shut down.", bullet=True)
    p.text(24, 120, "File / View / Disk: Manage folders, switch icon/list views, open new windows.", bullet=True)
    p.text(24, 138, "Select / Page / Options: Keyboard selection, display modes, Preferences, Dock pins.", bullet=True)
    p.text(24, 156, "Help: Opens this illustrated Veranda Help, the full text manual, or About Veranda.", bullet=True)
    p.text(16, 184, "Top-Right Status Icons", bold=True)
    p.badge(3, 25, 22, CYAN, "Wi-Fi Status Icon")
    p.text(216, 200, "Shows connected/offline state; click to open Wi-Fi config.")
    p.badge(3, 28, 22, CHROME, "Speaker & Clock")
    p.text(216, 224, "Click speaker for volume; click clock for Date & Time.")
    p.text(16, 260, "Folder Windows & the Dock", bold=True)
    p.text(24, 278, "Drag title bars to move windows; drag the bottom-right grip to resize.", bullet=True)
    p.text(24, 296, "Pin any file or app via Options > Pin to the dock; right-click dock items to manage.", bullet=True)
    p.text(24, 314, "Use Back, Forward, Icons/List toggles, and live Search right in each window toolbar.", bullet=True)
    p.callout(44, 10, SKY2, "Alt+Tab Task Switching",
              "Press Alt+Tab inside a native Veranda app to put it aside in banked RAM and switch back.")

    p = add_page(0, 3, 3, "Display & Memory")
    p.head(56, CYAN, "Display Modes, Themes & Memory")
    p.text(16, 84, "Display Modes (Options Menu)", bold=True)
    p.badge(3, 13, 16, SELECT, "640 x 480")
    p.text(168, 104, "Default high-res desktop (80 x 60 cards, Sunroom Look 3).")
    p.badge(3, 16, 16, CHROME, "640 x 240")
    p.text(168, 128, "Half-height wide mode for classic proportions.")
    p.badge(3, 19, 16, CHROME, "320 x 240")
    p.text(168, 152, "Compact large-pixel mode.")
    p.text(16, 188, "Memory Layout (512 KB vs 2 MB X16)", bold=True)
    p.box(3, 26, 74, 13, PAPER, "", frame=True)
    p.box(5, 28, 28, 4, GREEN, "User & App Banks", frame=True)
    p.box(35, 28, 18, 4, YELLOW, "RBOOT + Copy", frame=True)
    p.box(55, 28, 20, 4, SKY2, "Kernel (10 banks)", frame=True)
    p.text(40, 264, "512 KB X16: 43 program banks (1..43); Veranda resident in banks 44..63.")
    p.text(40, 282, "2 MB X16:  235 program banks (1..235); Veranda resident in banks 236..255.")
    p.text(16, 326, "Leaving & Returning to Veranda", bold=True)
    p.text(24, 344, "Options > BASIC (keep Veranda) drops to BASIC while keeping Veranda resident.", bullet=True)
    p.text(24, 362, "Type SYS 35328 or run RBOOT in BASIC to jump straight back to your desktop.", bullet=True)
    p.text(24, 380, "Options > Quit Veranda (Ctrl+Q) exits completely and frees all memory.", bullet=True)

    # ---------------- TOPIC 1: Files & Folders (2 pages) ----------------
    p = add_page(1, 1, 2, "Browsing & Organizing")
    p.head(56, GREEN, "Browsing Files & Folders")
    p.text(16, 84, "Folder Views & Sorting (View Menu)", bold=True)
    p.text(24, 102, "Switch between Large Icons (By icon) and compact List (By small icon).", bullet=True)
    p.text(24, 120, "Sort files By name, By size, By date, or By type at any time.", bullet=True)
    p.text(24, 138, "Use Ctrl+Up or double-click '..' to move up to the parent folder.", bullet=True)
    p.text(16, 170, "Standard SD Card Layout", bold=True)
    p.box(3, 24, 74, 17, PAPER, "", frame=True)
    p.icon(6, 26, IC_FOLDER, "/VERANDA")
    p.text(120, 212, "VERANDA.PRG, VERANDA.SYS, SHELL.cvt, RBOOT, system files")
    p.icon(6, 33, IC_APPS, "APPS/")
    p.text(120, 268, "Eight app folders (Office, Graphics, Internet, Tools, ...)")
    p.text(120, 286, "HELP/ holds this guide (GUIDE.VHP) & plain-text manual.")
    p.text(120, 304, "DOCUMENTS/ holds your letters, songs, and BASIC examples.")
    p.callout(44, 10, GREEN, "Creating New Folders",
              "Choose File > New folder to create a subfolder inside the active window.")

    p = add_page(1, 2, 2, "File Actions & Trash")
    p.head(56, GREEN, "Copying, Moving, Renaming & Trash")
    p.text(16, 84, "File Menu Operations", bold=True)
    p.keyrow(104, "Ctrl+O", "Open selected file, folder, or application")
    p.keyrow(128, "New folder", "Create a new subfolder in the current directory")
    p.keyrow(152, "Ctrl+D", "Duplicate the selected file")
    p.keyrow(176, "Rename", "Rename the selected file or folder")
    p.keyrow(200, "Del", "Move selected item to Trash (or delete in Trash)")
    p.keyrow(224, "Ctrl+I", "Get info: inspect file size, type, and attributes")
    p.keyrow(248, "Copy / Move", "Pick up item, then open target folder & choose Put here")
    p.keyrow(272, "Ctrl+F", "Find files across folders by name")
    p.keyrow(296, "Ctrl+P", "Print selected document or screen to PDF")
    p.text(16, 334, "Drag & Drop", bold=True)
    p.text(24, 352, "Drag any file icon onto a folder window, sidebar place, or the Trash icon.", bullet=True)
    p.text(24, 370, "Use Disk > Trash to inspect deleted files and Disk > Empty trash to free space.", bullet=True)

    # ---------------- TOPIC 2: Apps & .PRG.WRAP (3 pages) ----------------
    p = add_page(2, 1, 3, "Running Apps & PRGs")
    p.head(56, YELLOW, "Running Native Apps & X16 .PRG Programs")
    p.text(16, 84, "Two Kinds of Programs on Veranda", bold=True)
    p.box(3, 13, 35, 16, SKY2, "Veranda Native (.cvt)", frame=True, titlebar=True)
    p.text(36, 136, "Runs inside Veranda's GUI.")
    p.text(36, 154, "Uses menus, windows, themes.")
    p.text(36, 172, "Supports Alt+Tab task switching.")
    p.text(36, 190, "Uses Veranda's file & net API.")
    p.box(42, 13, 35, 16, YELLOW, "Plain X16 (.PRG)", frame=True, titlebar=True)
    p.text(348, 136, "Runs full-screen via BASIC.")
    p.text(348, 154, "Veranda stays cached in high banks.")
    p.text(348, 172, "Shows Run dialog before launch.")
    p.text(348, 190, "Clean exit returns to Veranda.")
    p.text(16, 250, "Launching from the Desktop", bold=True)
    p.text(24, 268, "Double-click any .cvt app, .PRG file, or associated document to open it.", bullet=True)
    p.text(24, 286, "Or open Veranda > Programs > <Category> from the menu bar.", bullet=True)
    p.text(24, 304, "Recent programs & Recent documents give one-click access to what you used last.", bullet=True)
    p.callout(43, 11, YELLOW, "Tip: Giving Plain .PRGs Nice Names & Icons",
              "Add a <name>.PRG.WRAP sidecar file next to any .PRG to give it a custom name and icon!")

    p = add_page(2, 2, 3, ".PRG.WRAP Format")
    p.head(56, YELLOW, "The <file>.PRG.WRAP Sidecar Format")
    p.text(16, 82, "Place <name>.PRG.WRAP in the same folder as <name>.PRG (ASCII, LF, max 2048 B).")
    # Diagram: SNAKE.PRG + SNAKE.PRG.WRAP -> Desktop Icon + Run Dialog
    p.box(3, 14, 24, 15, PAPER, "SNAKE.PRG.WRAP", frame=True, titlebar=True)
    p.text(32, 136, "#VERANDA-WRAP 1", bold=True)
    p.text(32, 154, "name=Snake")
    p.text(32, 172, "mode=fullscreen")
    p.text(32, 190, "[icon]   (32x32)")
    p.text(32, 208, "[small]  (16x16)")
    p.hline(224, 296, 172, style=1)
    p.box(38, 14, 39, 15, SIDEBAR, "What Veranda Uses It For", frame=True, titlebar=True)
    p.icon(41, 18, IC_WRAP, "Snake")
    p.text(400, 144, "Directory & Dock Icon", bold=True)
    p.text(400, 162, "Custom 32x32 / 16x16 art")
    p.text(400, 184, "Run Dialog Title", bold=True)
    p.text(400, 202, "Shows 'Snake' instead of raw name.")
    p.text(16, 252, "Supported Keys (lowercase, key=value)", bold=True)
    p.keyrow(272, "name=", "Display name (1-24 ASCII chars); shown in the Run dialog")
    p.keyrow(296, "mode=", "fullscreen (default) or windowed (v1 runs full-screen)")
    p.keyrow(320, "args=", "Optional arguments (0-32 chars; parsed and stored)")
    p.callout(45, 9, GREEN, "Fallback Safety",
              "Missing header or invalid icon lines fall back cleanly to the generic *Prg icon.")

    p = add_page(2, 3, 3, "Icons & Project-X16")
    p.head(56, YELLOW, "Sidecar Icons & Project-X16 Integration")
    p.text(16, 84, "Embedded Icon Blocks", bold=True)
    p.text(24, 102, "[icon] holds exactly 32 lines of 32 characters (large icon).", bullet=True)
    p.text(24, 120, "[small] holds 16 lines of 16 characters (optional; auto-scaled from [icon]).", bullet=True)
    p.text(24, 138, "Palette alphabet: '.' transparent, 'K' theme ink, 'a'-'o' icon colours 1-15.", bullet=True)
    p.text(16, 172, "Where Sidecar Icons Appear", bold=True)
    p.box(3, 24, 22, 10, PAPER, "Folder View", frame=True, titlebar=True)
    p.icon(11, 28, IC_WRAP, "Game")
    p.box(29, 24, 22, 10, PAPER, "Dock Pins", frame=True, titlebar=True)
    p.icon(37, 28, IC_WRAP, "Pinned")
    p.box(55, 24, 22, 10, PAPER, "Run Dialog", frame=True, titlebar=True)
    p.text(452, 228, "Shows name=")
    p.text(452, 244, "and mode=.")
    p.text(16, 294, "Creating .PRG.WRAP with Project-X16", bold=True)
    p.text(24, 312, "Project-X16 writes valid #VERANDA-WRAP 1 files automatically from its", bullet=True)
    p.text(24, 330, "Veranda project page or via CLI: --wrapper get | set.", bullet=True)
    p.callout(45, 9, CYAN, "Fast Folder Browsing",
              "Sidecars are read only when icons draw or run, keeping folder listings snappy.")

    # ---------------- TOPIC 3: Built-in Apps (2 pages) ----------------
    p = add_page(3, 1, 2, "Office, Graphics & Media")
    p.head(56, SKY2, "Built-in Applications (Part 1)")
    p.box(3, 10, 36, 22, PAPER, "Office", frame=True, titlebar=True)
    p.text(36, 104, "View: Fast text & manual reader", bullet=True)
    p.text(36, 122, "Veranda Edit: Plain text editor", bullet=True)
    p.text(36, 140, "Veranda PDF: PDF viewer", bullet=True)
    p.text(36, 158, "Calculator, Note Pad, Calendar", bullet=True)
    p.text(36, 176, "Dex: Address book", bullet=True)
    p.text(36, 194, "PhotoMgr & TextMgr: Clipboards", bullet=True)
    p.box(41, 10, 36, 22, PAPER, "Graphics", frame=True, titlebar=True)
    p.text(340, 104, "Paint: 8-bpp colour painting", bullet=True)
    p.text(340, 122, "Colour Paint: Classic colour paint", bullet=True)
    p.text(340, 140, "Veranda Pictures: JPG/PNG/GIF/BMP", bullet=True)
    p.text(340, 158, "FontEd: Bitmap font editor", bullet=True)
    p.box(3, 34, 74, 13, PAPER, "Music and Video", frame=True, titlebar=True)
    p.text(36, 296, "Veranda Composer: YM2151 loop & song studio (.VCS) with sample kit", bullet=True)
    p.text(36, 314, "MIDI Player: Melodius & ZSMKit music playback (.MID, .ZSM)", bullet=True)
    p.text(36, 332, "Veranda Radio: Streaming chip music, ZSM & MIDI radio stations", bullet=True)
    p.callout(49, 7, SKY2, "Launching Any App",
              "Find all apps under Veranda > Programs or inside /VERANDA/APPS.")

    p = add_page(3, 2, 2, "Net, Dev, AI & Tools")
    p.head(56, SKY2, "Built-in Applications (Part 2)")
    p.box(3, 10, 36, 22, PAPER, "Internet & AI", frame=True, titlebar=True)
    p.text(36, 104, "Veranda Web: Simple web browser", bullet=True)
    p.text(36, 122, "Veranda Gemini & Wikipedia", bullet=True)
    p.text(36, 140, "Veranda Gopher & Veranda FTP", bullet=True)
    p.text(36, 158, "Veranda Chat (IRC) & Term", bullet=True)
    p.text(36, 176, "Veranda Maps: OpenStreetMap", bullet=True)
    p.text(36, 194, "Veranda Claude & Veranda Ask", bullet=True)
    p.box(41, 10, 36, 22, PAPER, "Programming", frame=True, titlebar=True)
    p.text(340, 104, "VeraBASIC: IDE, compiler & help", bullet=True)
    p.text(340, 122, "Veranda Console: BASIC & DOS", bullet=True)
    p.text(340, 140, "Pixel Editor: Icons & sprites", bullet=True)
    p.text(340, 158, "Veranda Asm: 65C02 assembler", bullet=True)
    p.box(3, 34, 74, 15, PAPER, "System & Tools", frame=True, titlebar=True)
    p.text(36, 296, "About this X16: Live hardware, ROM, VERA, RAM, SD & modem diagnostics", bullet=True)
    p.text(36, 314, "Disk Tools & Archive: SD card health, free space, and archives", bullet=True)
    p.text(36, 332, "Preferences, Veranda Update, Veranda Shop, Veranda Wi-Fi & Veranda Dev", bullet=True)
    p.text(36, 350, "Veranda Help: This interactive guide (Help > Veranda Help or F1)", bullet=True)

    # ---------------- TOPIC 4: Wi-Fi & Veranda Dev (3 pages) ----------------
    p = add_page(4, 1, 3, "Wi-Fi & Status Bar")
    p.head(56, PURPLE, "Wi-Fi Card & Menu Bar Status Icon")
    p.text(16, 84, "Serial Wi-Fi Modem Support", bold=True)
    p.text(24, 102, "Veranda supports X16 serial Wi-Fi cards (Zimodem firmware) at up to 115200 baud.", bullet=True)
    p.text(24, 120, "Default UART address is $9FE0 (configurable via MODEM.CFG or About this X16).", bullet=True)
    p.text(16, 154, "Menu Bar Wi-Fi Indicator", bold=True)
    p.box(3, 22, 74, 13, PAPER, "", frame=True)
    p.icon(6, 24, IC_WIFI, "Wi-Fi")
    p.text(112, 192, "The top-right Wi-Fi icon checks modem state without blocking the desktop.")
    p.text(112, 212, "Click the icon at any time to launch Veranda Wi-Fi and manage SSIDs.")
    p.text(112, 232, "Use About this X16 > Ask the modem to check firmware & UART port.")
    p.callout(39, 11, PURPLE, "Network Applications",
              "Once connected, Web, Gemini, Gopher, FTP, Chat, Maps, Radio, Update & Dev work online.")

    p = add_page(4, 2, 3, "Veranda Dev Workflow")
    p.head(56, PURPLE, "Veranda Dev: Remote Push & Run Over Wi-Fi")
    p.text(16, 80, "Veranda Dev turns your X16 into a network dev server for your laptop or PC.")
    # Architecture diagram: PC / Project-X16 <--> Wi-Fi / UART 115200 <--> X16 Veranda Dev
    p.box(3, 14, 23, 15, SKY2, "Dev Host (PC)", frame=True, shadow=True, titlebar=True)
    p.text(36, 138, "Project-X16 / CLI")
    p.text(36, 156, "Build .PRG / .WRAP")
    p.text(36, 174, "PUT / LIST / FETCH")
    p.text(36, 192, "RUN / SHOT / SESS")
    p.hline(216, 296, 164, style=2)
    p.badge(27, 22, 10, YELLOW, "TCP/Wi-Fi")
    p.box(38, 14, 39, 15, PURPLE, "Commander X16 (Veranda Dev)", frame=True, shadow=True, titlebar=True)
    p.icon(41, 18, IC_X16, "X16")
    p.text(392, 146, "VDEV1 ... sub=1 pull=1 del=1 q=1")
    p.text(392, 166, "115200 baud UART + packet retry")
    p.text(392, 186, "Writes to /DEV/<project> on SD")
    p.text(392, 206, "Runs PRG & returns to Veranda")
    p.text(16, 248, "Core Dev Protocol Commands", bold=True)
    p.keyrow(272, "AUTH / PUT", "Authenticate and upload files or subfolders to the X16")
    p.keyrow(296, "LIST / FETCH", "List directories and pull files back to the dev host")
    p.keyrow(320, "DEL / RMDIR", "Remove files or folders remotely; STAT checks status")
    p.keyrow(344, "RUN / SHOT", "Launch a program on real hardware or capture a screenshot")
    p.keyrow(368, "RESTART / BYE", "Restart Veranda Dev cleanly or close the current session")

    p = add_page(4, 3, 3, "Dev q=1 Multi-Session")
    p.head(56, PURPLE, "Veranda Dev q=1: Queue, SESS LIST & DROP")
    p.text(16, 82, "Veranda Dev advertises q=1 so multiple tools can coordinate without collisions.")
    # Queue diagram
    p.box(3, 14, 22, 11, GREEN, "Slot 0: Active", frame=True, titlebar=True)
    p.text(36, 140, "Runs commands.")
    p.text(36, 158, "Full protocol access.")
    p.box(29, 14, 22, 11, YELLOW, "Slots 1 & 2: Queue", frame=True, titlebar=True)
    p.text(244, 140, "Get BUSY <pos> <n>.")
    p.text(244, 158, "Auto-promoted next.")
    p.box(55, 14, 22, 11, RED, "4th+ Client", frame=True, titlebar=True)
    p.text(452, 140, "Gets BUSY 0 2.")
    p.text(452, 158, "Closed cleanly.")
    p.text(16, 218, "Session Management Commands", bold=True)
    p.keyrow(240, "SESS", "Returns OK wait=<n> (backward-compatible waiting count)")
    p.keyrow(264, "SESS LIST", "Lists all slots: S <slot> <state> <id> <ip> <auth> <idle> ...")
    p.keyrow(288, "DROP 1 | 2", "Evict a queued client from slot 1 or slot 2")
    p.keyrow(312, "DROP SELF", "Cleanly disconnect your own active session (OK bye)")
    p.callout(43, 11, GREEN, "Disconnected Clients Auto-Pruned",
              "If a waiting client drops (NO CARRIER), Dev removes it from the queue automatically.")

    # ---------------- TOPIC 5: Shortcuts & Tips (2 pages) ----------------
    p = add_page(5, 1, 2, "Desktop Shortcuts")
    p.head(56, ORANGE, "Desktop & File Menu Keyboard Shortcuts")
    p.keyrow(80, "F1", "Open Veranda Help")
    p.keyrow(104, "Alt+F4", "Shut down dialog")
    p.keyrow(128, "Alt+Tab", "Switch between Veranda and apps put aside")
    p.keyrow(152, "Ctrl+Q", "Quit Veranda to BASIC")
    p.hline(16, 623, 176, style=0)
    p.keyrow(184, "Ctrl+O", "Open selected file, folder, or app")
    p.keyrow(208, "Ctrl+D", "Duplicate selected file")
    p.keyrow(232, "Del / Ctrl+BS", "Delete selected item (move to Trash)")
    p.keyrow(256, "Ctrl+I", "Get info on selected item")
    p.keyrow(280, "Ctrl+F", "Find files by name")
    p.keyrow(304, "Ctrl+P", "Print selected document to PDF")
    p.keyrow(328, "Ctrl+R", "Refresh current folder window")
    p.keyrow(352, "Ctrl+Up", "Go up to parent folder")
    p.keyrow(376, "Ctrl+N / W", "Open new folder window / Close active window")

    p = add_page(5, 2, 2, "Selection & Help Keys")
    p.head(56, ORANGE, "Selection, Paging & Veranda Help Controls")
    p.text(16, 84, "Desktop Selection & Window Paging", bold=True)
    p.keyrow(104, "Home", "Select first item in the active folder window")
    p.keyrow(128, "Tab / Sh+Tab", "Select next / previous item")
    p.keyrow(152, "Esc", "Clear selection (or cancel an active drag)")
    p.keyrow(176, "PgDn / PgUp", "Next / previous page in a multi-page folder")
    p.text(16, 208, "Inside Veranda Help", bold=True)
    p.keyrow(232, "Left / Right", "Turn to previous or next Help page (also PgUp / PgDn)")
    p.keyrow(256, "Home / T / BS", "Jump back to the Table of Contents")
    p.keyrow(280, "1 - 6", "Open topic 1 through 6 directly from the Contents view")
    p.keyrow(304, "A", "Open the About Veranda window")
    p.keyrow(328, "Esc / Ctrl+Q", "Return to Contents, or quit Veranda Help to desktop")
    p.callout(44, 10, ORANGE, "Need the Full Text Reference?",
              "Choose Help > Manual (text) on the main menu bar to open the complete manual in View.")

    # Verify topic page counts match
    topic_entries = []
    for tid, (title, sub, color, icon_id) in enumerate(topics):
        tpages = [idx for idx, (pt, _) in enumerate(pages) if pt == tid]
        assert tpages, f"topic {tid} has no pages"
        first_page = tpages[0]
        count = len(tpages)
        assert tpages == list(range(first_page, first_page + count)), "topic pages must be contiguous"
        tb = _b(title, 27)
        sb = _b(sub, 15)
        entry = tb + b"\x00" * (28 - len(tb)) + sb + b"\x00" * (16 - len(sb))
        entry += struct.pack("<BBBB", first_page, count, color, icon_id)
        topic_entries.append(entry)

    page_blobs = [pb.finish() for _, pb in pages]
    ntopics = len(topics)
    npages = len(page_blobs)

    header = struct.pack("<4sBB10s", b"VHP1", ntopics, npages, b"\x00" * 10)
    dir_bytes = b"".join(topic_entries)
    index_size = npages * 4
    data_start = len(header) + len(dir_bytes) + index_size

    index_bytes = bytearray()
    off = data_start
    for blob in page_blobs:
        assert off + len(blob) < 65536, "GUIDE.VHP exceeds 64 KB offset table"
        index_bytes += struct.pack("<HH", off, len(blob))
        off += len(blob)

    out = header + dir_bytes + bytes(index_bytes) + b"".join(page_blobs)
    return out, ntopics, npages, max(len(b) for b in page_blobs)


def main():
    out, ntopics, npages, maxp = build_guide()
    if len(sys.argv) == 2 and sys.argv[1] == "--check":
        print(f"mkguide: OK ({ntopics} topics, {npages} pages, max page {maxp} B, total {len(out)} B)")
        return
    if len(sys.argv) != 2:
        sys.exit("usage: mkguide.py <out-file> | --check")
    dst = sys.argv[1]
    os.makedirs(os.path.dirname(os.path.abspath(dst)), exist_ok=True)
    with open(dst, "wb") as f:
        f.write(out)
    print(f"mkguide: wrote {dst} ({ntopics} topics, {npages} pages, max page {maxp} B, total {len(out)} B)")


if __name__ == "__main__":
    main()
