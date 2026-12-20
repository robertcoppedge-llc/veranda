/* Veranda Help & About Veranda (apps/help).
   Reads illustrated, paged topics on demand from /VERANDA/HELP/GUIDE.VHP
   (built by tools/mkguide.py) so resident shell RAM stays free.
   MIT licence (see LICENSE). */
#include <veranda.h>
#include <vr.h>
#include <vrwin.h>
#include <theme.h>
#include <string.h>
#include "../sysui/sysui.h"
#include "guide.h"

#ifndef VR_RELEASE
#define VR_RELEASE "1.0.8"
#endif
#ifndef VR_BUILD
#define VR_BUILD "dev"
#endif

/*---------------------------------------------------------------- guide index */
struct topic {
    char title[28];
    char sub[16];
    unsigned char first_page;
    unsigned char page_count;
    unsigned char color;
    unsigned char icon_id;
};

struct pindex {
    unsigned int offset;
    unsigned int length;
};

static unsigned char ntopics, npages;
static struct topic topics[VHP_MAX_TOPICS];
static struct pindex pindex[VHP_MAX_PAGES];
static unsigned char pagebuf[VHP_PAGE_BUF];
static unsigned char guide_ok;
static unsigned char guide_dir_help;    /* 1: /VERANDA/HELP, 0: cwd */

/*---------------------------------------------------------------- app state */
#define MODE_TOC   0
#define MODE_PAGE  1
#define MODE_ABOUT 2

static unsigned char mode = MODE_TOC;
static unsigned char sel_topic = 0;
static unsigned char cur_page = 0;
static unsigned char launched_about = 0;
static char strbuf[110];
static char titlebuf[56];
static char stat_r[32];

static const struct vrwin main_win = { 0, 2, 80, 58, 2, 2, 0 };

/* toolbar: x, w in cards */
static const struct btn tools[] = {
    {  1, 11, "Contents" },
    { 13,  9, "< Prev"   },
    { 23,  9, "Next >"   },
    { 34,  9, "About"    },
    { 70,  9, "Close"    }
};
#define NTOOLS 5

/* hotspot IDs */
#define HOT_TOPIC0 10
#define HOT_ABOUT  30
#define HOT_OK     31
#define HOT_GOHELP 32

/*---------------------------------------------------------------- file I/O */
static unsigned char open_guide(void)
{
    unsigned char h;
    if (guide_dir_help) {
        ChDir("/VERANDA/HELP");
        h = FOpen("GUIDE.VHP", 'r');
        if (h)
            return h;
    }
    h = FOpen("GUIDE.VHP", 'r');
    if (h) {
        guide_dir_help = 0;
        return h;
    }
    ChDir("/VERANDA/HELP");
    h = FOpen("GUIDE.VHP", 'r');
    if (h)
        guide_dir_help = 1;
    return h;
}

static unsigned char load_index(void)
{
    unsigned char h, hdr[16], b[4], i;
    unsigned int n;
    guide_dir_help = 1;
    h = open_guide();
    if (!h)
        return 0;
    n = FRead(h, hdr, 16);
    if (n != 16 || hdr[0] != VHP_MAGIC0 || hdr[1] != VHP_MAGIC1 ||
        hdr[2] != VHP_MAGIC2 || hdr[3] != VHP_MAGIC3) {
        FClose(h);
        return 0;
    }
    ntopics = hdr[4];
    npages = hdr[5];
    if (ntopics == 0 || ntopics > VHP_MAX_TOPICS || npages == 0 || npages > VHP_MAX_PAGES) {
        FClose(h);
        return 0;
    }
    for (i = 0; i < ntopics; ++i) {
        if (FRead(h, &topics[i], VHP_TOPIC_SIZE) != VHP_TOPIC_SIZE) {
            FClose(h);
            return 0;
        }
    }
    for (i = 0; i < npages; ++i) {
        if (FRead(h, b, 4) != 4) {
            FClose(h);
            return 0;
        }
        pindex[i].offset = b[0] | ((unsigned int)b[1] << 8);
        pindex[i].length = b[2] | ((unsigned int)b[3] << 8);
    }
    FClose(h);
    return 1;
}

static unsigned char load_page(unsigned char idx)
{
    unsigned char h;
    unsigned int len, n;
    if (!guide_ok || idx >= npages)
        return 0;
    len = pindex[idx].length;
    if (len == 0 || len > VHP_PAGE_BUF)
        return 0;
    h = open_guide();
    if (!h)
        return 0;
    FSeek(h, pindex[idx].offset, 0);
    n = FRead(h, pagebuf, len);
    FClose(h);
    return n == len;
}

/*---------------------------------------------------------------- graphics */
static void clear_body(void)
{
    ColorRect(0, 80, 6, 52, PAPER);
    ui_clear(BODY_TOP, BODY_BOT);
}

static void draw_shadow(unsigned int l, unsigned int t, unsigned int r, unsigned int b)
{
    SetPattern(1);
    WRectangle(r + 1, t + 3, r + 3, b + 3);
    WRectangle(l + 3, b + 1, r + 3, b + 3);
    SetPattern(0);
}

static void draw_icon(unsigned char cx, unsigned char cy, unsigned char id, const char *label)
{
    unsigned int x = (unsigned int)cx * 8;
    unsigned int y = (unsigned int)cy * 8;
    unsigned char col = CYAN;

    switch (id) {
    case IC_DESKTOP: col = CYAN;   break;
    case IC_FOLDER:  col = YELLOW; break;
    case IC_WRAP:    col = ORANGE; break;
    case IC_APPS:    col = SKY2;   break;
    case IC_WIFI:    col = PURPLE; break;
    case IC_KEYS:    col = GREEN;  break;
    case IC_TRASH:   col = CHROME; break;
    case IC_X16:     col = SKY2;   break;
    }
    /* 4x3 card icon tile (32x24 px) */
    ColorRect(cx, 4, cy, 3, col);
    SetPattern(0);
    WRectangle(x, y, x + 31, y + 23);
    WFrameRectangle(0xFF, x, y, x + 31, y + 23);

    switch (id) {
    case IC_DESKTOP:
        WHorizontalLine(0xFF, x + 1, x + 30, y + 5);
        WFrameRectangle(0xFF, x + 4, y + 8, x + 20, y + 18);
        WRectangle(x + 24, y + 9, x + 27, y + 12);
        WRectangle(x + 24, y + 15, x + 27, y + 18);
        break;
    case IC_FOLDER:
        WFrameRectangle(0xFF, x + 3, y + 4, x + 13, y + 8);
        WFrameRectangle(0xFF, x + 3, y + 8, x + 28, y + 20);
        break;
    case IC_WRAP:
        WFrameRectangle(0xFF, x + 4, y + 3, x + 21, y + 19);
        WFrameRectangle(0xFF, x + 11, y + 6, x + 27, y + 20);
        WHorizontalLine(0xFF, x + 14, x + 24, y + 11);
        WHorizontalLine(0xFF, x + 14, x + 24, y + 15);
        break;
    case IC_APPS:
        WFrameRectangle(0xFF, x + 4, y + 4, x + 14, y + 11);
        WFrameRectangle(0xFF, x + 17, y + 4, x + 27, y + 11);
        WFrameRectangle(0xFF, x + 4, y + 13, x + 14, y + 20);
        WFrameRectangle(0xFF, x + 17, y + 13, x + 27, y + 20);
        break;
    case IC_WIFI:
        WHorizontalLine(0xFF, x + 6, x + 25, y + 6);
        WHorizontalLine(0xFF, x + 9, x + 22, y + 11);
        WHorizontalLine(0xFF, x + 12, x + 19, y + 15);
        SetPattern(1);
        WRectangle(x + 14, y + 18, x + 17, y + 20);
        SetPattern(0);
        break;
    case IC_KEYS:
        WFrameRectangle(0xFF, x + 3, y + 5, x + 28, y + 19);
        WHorizontalLine(0xFF, x + 6, x + 10, y + 9);
        WHorizontalLine(0xFF, x + 13, x + 17, y + 9);
        WHorizontalLine(0xFF, x + 20, x + 25, y + 9);
        WHorizontalLine(0xFF, x + 8, x + 23, y + 15);
        break;
    case IC_TRASH:
        WHorizontalLine(0xFF, x + 7, x + 24, y + 5);
        WFrameRectangle(0xFF, x + 9, y + 6, x + 22, y + 20);
        WVerticalLine(0xFF, x + 13, y + 8, y + 18);
        WVerticalLine(0xFF, x + 18, y + 8, y + 18);
        break;
    case IC_X16:
        WFrameRectangle(0xFF, x + 5, y + 4, x + 26, y + 16);
        WHorizontalLine(0xFF, x + 9, x + 22, y + 19);
        WVerticalLine(0xFF, x + 15, y + 16, y + 19);
        break;
    }

    if (label && label[0]) {
        unsigned int w = ui_width(label, 0);
        unsigned int lx = x + 16;
        if (w / 2 < lx)
            lx -= w / 2;
        else
            lx = 0;
        ui_text(lx, y + 24, label, 0);
    }
}

static void draw_veranda_emblem(unsigned char cx, unsigned char cy)
{
    unsigned int x = (unsigned int)cx * 8;
    unsigned int y = (unsigned int)cy * 8;
    /* A 10x7 card Sunroom window emblem (80x56 px) */
    ColorRect(cx, 10, cy, 3, SKY2);
    ColorRect(cx + 6, 3, cy + 1, 2, YELLOW);
    ColorRect(cx, 10, cy + 3, 2, SAGE);
    ColorRect(cx, 10, cy + 5, 2, CYAN);
    SetPattern(0);
    WFrameRectangle(0xFF, x, y, x + 79, y + 55);
    WFrameRectangle(0xFF, x + 2, y + 2, x + 77, y + 53);
    /* Window mullions */
    WVerticalLine(0xFF, x + 39, y + 2, y + 53);
    WVerticalLine(0xFF, x + 40, y + 2, y + 53);
    WHorizontalLine(0xFF, x + 2, x + 77, y + 27);
    WHorizontalLine(0xFF, x + 2, x + 77, y + 28);
    /* Sun motif */
    WFrameRectangle(0xFF, x + 52, y + 9, x + 66, y + 21);
    draw_shadow(x, y, x + 79, y + 55);
}

/*---------------------------------------------------------------- bytecode renderer */
static unsigned int rd16(const unsigned char *p)
{
    return p[0] | ((unsigned int)p[1] << 8);
}

static void copy_str(char *dst, const unsigned char *src, unsigned char len)
{
    if (len >= sizeof strbuf)
        len = sizeof strbuf - 1;
    memcpy(dst, src, len);
    dst[len] = 0;
}

static void render_page(void)
{
    const unsigned char *p = pagebuf;
    unsigned char tid, pin, ptot, op;
    unsigned int x0, y0, x1, y1;
    unsigned char cx, cy, cw, ch, col, flags, len, dlen, st;
    char *q;

    if (!load_page(cur_page)) {
        clear_body();
        ui_text(24, 80, "Could not load /VERANDA/HELP/GUIDE.VHP.", 1);
        ui_text(24, 104, "Copy GUIDE.VHP into /VERANDA/HELP on the SD card.", 0);
        return;
    }

    tid = p[0];
    pin = p[1];
    ptot = p[2];
    strncpy(titlebuf, "Veranda Help - ", sizeof titlebuf - 1);
    titlebuf[sizeof titlebuf - 1] = 0;
    if (tid < ntopics)
        strncat(titlebuf, topics[tid].title, sizeof titlebuf - strlen(titlebuf) - 1);
    vr_win_title(&main_win, titlebuf);

    clear_body();
    ui_toolbar(tools, NTOOLS, 0xFF);

    p += VHP_PAGE_HDR;
    while ((op = *p++) != OP_END) {
        if (op == OP_HEAD) {
            y0 = rd16(p); p += 2;
            col = *p++;
            len = *p++;
            cy = (unsigned char)(y0 >> 3);
            copy_str(strbuf, p, len); p += len;
            ColorRect(2, 76, cy, 2, col);
            WFrameRectangle(0xFF, 16, (unsigned int)cy * 8, 623, (unsigned int)cy * 8 + 15);
            ui_text(24, (unsigned int)cy * 8, strbuf, 1);
        } else if (op == OP_TEXT) {
            x0 = rd16(p); p += 2;
            y0 = rd16(p); p += 2;
            flags = *p++;
            len = *p++;
            copy_str(strbuf, p, len); p += len;
            if (flags & 2) {
                SetPattern(1);
                WRectangle(x0 - 8, y0 + 6, x0 - 5, y0 + 9);
                SetPattern(0);
            }
            ui_text(x0, y0, strbuf, flags & 1);
        } else if (op == OP_KEYROW) {
            y0 = rd16(p); p += 2;
            len = *p++;
            cy = (unsigned char)(y0 >> 3);
            copy_str(strbuf, p, len); p += len;
            ColorRect(3, 14, cy, 2, CHROME);
            ui_rframe(24, (unsigned int)cy * 8, 135, (unsigned int)cy * 8 + 15);
            ui_text(32, (unsigned int)cy * 8, strbuf, 1);
            dlen = *p++;
            copy_str(strbuf, p, dlen); p += dlen;
            ui_text(148, (unsigned int)cy * 8, strbuf, 0);
        } else if (op == OP_BOX) {
            cx = *p++; cy = *p++; cw = *p++; ch = *p++;
            col = *p++; flags = *p++; len = *p++;
            x0 = (unsigned int)cx * 8;
            y0 = (unsigned int)cy * 8;
            x1 = x0 + (unsigned int)cw * 8 - 1;
            y1 = y0 + (unsigned int)ch * 8 - 1;
            copy_str(strbuf, p, len); p += len;
            ColorRect(cx, cw, cy, ch, col);
            SetPattern(0);
            WRectangle(x0, y0, x1, y1);
            if (flags & 4) {
                ColorRect(cx, cw, cy, 2, (col == PAPER || col == SIDEBAR) ? TITLE : col);
                WHorizontalLine(0xFF, x0, x1, y0 + 15);
            }
            if (flags & 1)
                WFrameRectangle(0xFF, x0, y0, x1, y1);
            if (flags & 2)
                draw_shadow(x0, y0, x1, y1);
            if (len)
                ui_text(x0 + 8, y0, strbuf, (flags & 4) ? 1 : 0);
        } else if (op == OP_HLINE) {
            x0 = rd16(p); p += 2;
            x1 = rd16(p); p += 2;
            y0 = rd16(p); p += 2;
            st = *p++;
            WHorizontalLine(0xFF, x0, x1, y0);
            if (st == 1 || st == 2) {
                WHorizontalLine(0xFF, x1 - 5, x1 - 1, y0 - 2);
                WHorizontalLine(0xFF, x1 - 3, x1 - 1, y0 - 1);
                WHorizontalLine(0xFF, x1 - 3, x1 - 1, y0 + 1);
                WHorizontalLine(0xFF, x1 - 5, x1 - 1, y0 + 2);
            }
            if (st == 2) {
                WHorizontalLine(0xFF, x0 + 1, x0 + 5, y0 - 2);
                WHorizontalLine(0xFF, x0 + 1, x0 + 3, y0 - 1);
                WHorizontalLine(0xFF, x0 + 1, x0 + 3, y0 + 1);
                WHorizontalLine(0xFF, x0 + 1, x0 + 5, y0 + 2);
            }
        } else if (op == OP_VLINE) {
            x0 = rd16(p); p += 2;
            y0 = rd16(p); p += 2;
            y1 = rd16(p); p += 2;
            st = *p++;
            WVerticalLine(0xFF, x0, y0, y1);
            if (st == 1) {
                WHorizontalLine(0xFF, x0 - 2, x0 + 2, y1 - 2);
                WHorizontalLine(0xFF, x0 - 1, x0 + 1, y1 - 1);
            }
        } else if (op == OP_BADGE) {
            cx = *p++; cy = *p++; cw = *p++; col = *p++; len = *p++;
            x0 = (unsigned int)cx * 8;
            y0 = (unsigned int)cy * 8;
            copy_str(strbuf, p, len); p += len;
            ColorRect(cx, cw, cy, 2, col);
            ui_rframe(x0, y0, x0 + (unsigned int)cw * 8 - 1, y0 + 15);
            ui_text(x0 + 8, y0, strbuf, 1);
        } else if (op == OP_ICON) {
            cx = *p++; cy = *p++; st = *p++; len = *p++;
            copy_str(strbuf, p, len); p += len;
            draw_icon(cx, cy, st, strbuf);
        } else if (op == OP_CALLOUT) {
            cy = *p++; ch = *p++; col = *p++;
            len = *p++;
            y0 = (unsigned int)cy * 8;
            y1 = y0 + (unsigned int)ch * 8 - 1;
            ColorRect(2, 76, cy, ch, SIDEBAR);
            ColorRect(2, 2, cy, ch, col);
            SetPattern(0);
            WRectangle(16, y0, 623, y1);
            WFrameRectangle(0xFF, 16, y0, 623, y1);
            WVerticalLine(0xFF, 31, y0, y1);
            copy_str(strbuf, p, len); p += len;
            ui_text(40, y0 + 8, strbuf, 1);
            dlen = *p++;
            copy_str(strbuf, p, dlen); p += dlen;
            ui_text(40, y0 + 28, strbuf, 0);
        } else {
            break;
        }
    }

    q = stat_r;
    strcpy(q, "Page ");
    q = ui_num(q + 5, pin);
    strcpy(q, " / ");
    q = ui_num(q + 3, ptot);
    strcpy(q, "  (");
    q = ui_num(q + 3, cur_page + 1);
    *q++ = '/';
    q = ui_num(q, npages);
    *q++ = ')';
    *q = 0;
    ui_status("Left/Right: page  |  Home/T: Contents  |  Esc: back", stat_r);
}

/*---------------------------------------------------------------- TOC view */
static void draw_toc_card(unsigned char i, unsigned char focused)
{
    unsigned char col = (i & 1) ? 41 : 3;
    unsigned char row = 15 + (i >> 1) * 11;
    unsigned int x0 = (unsigned int)col * 8;
    unsigned int y0 = (unsigned int)row * 8;
    unsigned int x1 = x0 + 36 * 8 - 1;
    unsigned int y1 = y0 + 9 * 8 - 1;
    char *q;

    ColorRect(col, 36, row, 9, focused ? SELECT : PAPER);
    ColorRect(col, 2, row, 9, topics[i].color);
    SetPattern(0);
    WRectangle(x0, y0, x1, y1);
    WFrameRectangle(0xFF, x0, y0, x1, y1);
    if (focused)
        WFrameRectangle(0xFF, x0 + 1, y0 + 1, x1 - 1, y1 - 1);
    draw_shadow(x0, y0, x1, y1);

    draw_icon(col + 3, row + 2, topics[i].icon_id, 0);
    strbuf[0] = (char)('1' + i);
    strbuf[1] = '.';
    strbuf[2] = ' ';
    strcpy(strbuf + 3, topics[i].title);
    ui_text(x0 + 64, y0 + 10, strbuf, 1);

    strcpy(strbuf, topics[i].sub);
    strcat(strbuf, "  -  ");
    q = ui_num(strbuf + strlen(strbuf), topics[i].page_count);
    strcpy(q, topics[i].page_count == 1 ? " page" : " pages");
    ui_text(x0 + 64, y0 + 34, strbuf, 0);

    ui_hot_add(x0, y0, x1, y1, (unsigned char)(HOT_TOPIC0 + i));
}

static void render_toc(void)
{
    unsigned char i;
    char *q;

    vr_win_title(&main_win, "Veranda Help - Table of Contents");
    clear_body();
    ui_toolbar(tools, NTOOLS, 0);

    /* Top header banner */
    ColorRect(3, 74, 7, 6, SIDEBAR);
    ColorRect(3, 2, 7, 6, CYAN);
    SetPattern(0);
    WRectangle(24, 56, 615, 103);
    WFrameRectangle(0xFF, 24, 56, 615, 103);
    ui_text(48, 62, "Veranda Help & Guide", 1);
    ui_text(48, 82, "Choose a topic below to explore how Veranda works on the Commander X16.", 0);

    if (!guide_ok) {
        ui_text(24, 136, "GUIDE.VHP not found in /VERANDA/HELP.", 1);
        ui_text(24, 160, "Run tools/mkguide.py to build /VERANDA/HELP/GUIDE.VHP.", 0);
    } else {
        for (i = 0; i < ntopics; ++i)
            draw_toc_card(i, i == sel_topic);
    }

    ui_button(24, 412, "About Veranda", HOT_ABOUT);
    ui_text(168, 414, "Press 1-6 or click any topic card.  Esc or Close returns to Desktop.", 0);

    q = stat_r;
    strcpy(q, "Contents (");
    q = ui_num(q + 10, npages);
    strcpy(q, " pages)");
    ui_status("Click a topic or use Arrows + Enter  |  A: About Veranda", stat_r);
}

/*---------------------------------------------------------------- About view */
static void render_about(void)
{
    vr_win_title(&main_win, "About Veranda");
    clear_body();
    ui_toolbar(tools, NTOOLS, 3);

    /* Hero banner */
    ColorRect(3, 74, 7, 11, SIDEBAR);
    SetPattern(0);
    WRectangle(24, 56, 615, 143);
    WFrameRectangle(0xFF, 24, 56, 615, 143);
    draw_shadow(24, 56, 615, 143);
    draw_veranda_emblem(6, 9);

    strcpy(strbuf, "Veranda ");
    strcat(strbuf, VR_RELEASE);
    ui_text(148, 68, strbuf, 1);
    ui_text(148, 90, "A graphical desktop environment for the Commander X16.", 0);
    strcpy(strbuf, "Build: ");
    strcat(strbuf, VR_BUILD);
    strcat(strbuf, "   |   MIT Licence   |   65C02 @ 8 MHz");
    ui_text(148, 114, strbuf, 0);

    /* Left card: What's inside Veranda */
    ColorRect(3, 36, 20, 28, PAPER);
    ColorRect(3, 36, 20, 2, CYAN);
    SetPattern(0);
    WRectangle(24, 160, 311, 383);
    WFrameRectangle(0xFF, 24, 160, 311, 383);
    WHorizontalLine(0xFF, 24, 311, 175);
    ui_text(34, 160, "Desktop & Recent Features", 1);
    ui_text(34, 184, "Sunroom Look 3 colour desktop & themes", 0);
    ui_text(34, 204, "Multi-window file manager & New folder", 0);
    ui_text(34, 224, "Dock with pinned apps & Alt+Tab switcher", 0);
    ui_text(34, 244, "<file>.PRG.WRAP sidecar names & icons", 0);
    ui_text(34, 264, "Top-bar Wi-Fi indicator & Veranda Wi-Fi", 0);
    ui_text(34, 284, "Veranda Dev q=1: BUSY, SESS LIST, DROP", 0);
    ui_text(34, 304, "40+ built-in apps, VeraBASIC & SDK", 0);
    ui_text(34, 324, "Paged Help guide with TOC & diagrams", 0);

    /* Right card: Platform & System */
    ColorRect(41, 36, 20, 28, PAPER);
    ColorRect(41, 36, 20, 2, SKY2);
    SetPattern(0);
    WRectangle(328, 160, 615, 383);
    WFrameRectangle(0xFF, 328, 160, 615, 383);
    WHorizontalLine(0xFF, 328, 615, 175);
    ui_text(338, 160, "Commander X16 Platform", 1);
    ui_text(338, 184, "Display: 640x480 / 640x240 / 320x240", 0);
    ui_text(338, 204, "VRAM: 128 KB VERA (16-colour UI map)", 0);
    ui_text(338, 224, "RAM: 512 KB (43 app banks) or 2 MB", 0);
    ui_text(338, 244, "     (235 app banks; 20 resident banks)", 0);
    ui_text(338, 264, "Storage: FAT32 SD card (/VERANDA)", 0);
    ui_text(338, 284, "Return from BASIC: SYS 35328 / RBOOT", 0);
    ui_text(338, 304, "Diagnostics: Apps > Tools > About X16", 0);
    ui_text(338, 324, "Full text manual: Help > Manual (text)", 0);

    /* Action buttons */
    ui_button(24, 404, "OK", HOT_OK);
    ui_button(96, 404, "Open Help Contents", HOT_GOHELP);

    strcpy(stat_r, "Veranda ");
    strcat(stat_r, VR_RELEASE);
    ui_status("Enter or Esc: close  |  Open Help Contents for the full guide", stat_r);
}

/*---------------------------------------------------------------- navigation */
static void show_toc(void)
{
    mode = MODE_TOC;
    render_toc();
}

static void show_page(unsigned char idx)
{
    if (!guide_ok || npages == 0)
        return;
    if (idx >= npages)
        idx = npages - 1;
    cur_page = idx;
    mode = MODE_PAGE;
    render_page();
}

static void show_about(void)
{
    mode = MODE_ABOUT;
    render_about();
}

static void open_topic(unsigned char t)
{
    if (!guide_ok || t >= ntopics)
        return;
    sel_topic = t;
    show_page(topics[t].first_page);
}

static void page_prev(void)
{
    if (mode != MODE_PAGE)
        return;
    if (cur_page > 0)
        show_page((unsigned char)(cur_page - 1));
    else
        show_toc();
}

static void page_next(void)
{
    if (mode == MODE_TOC) {
        open_topic(sel_topic);
        return;
    }
    if (mode == MODE_PAGE && cur_page + 1 < npages)
        show_page((unsigned char)(cur_page + 1));
}

static void quit_app(void)
{
    EnterDeskTop();
}

/*---------------------------------------------------------------- menus */
static void m_about(void) { GotoFirstMenu(); show_about(); }
static void m_quit(void)  { GotoFirstMenu(); quit_app(); }
static void m_toc(void)   { GotoFirstMenu(); show_toc(); }
static void m_prev(void)  { GotoFirstMenu(); page_prev(); }
static void m_next(void)  { GotoFirstMenu(); page_next(); }
static void m_t0(void)    { GotoFirstMenu(); open_topic(0); }
static void m_t1(void)    { GotoFirstMenu(); open_topic(1); }
static void m_t2(void)    { GotoFirstMenu(); open_topic(2); }
static void m_t3(void)    { GotoFirstMenu(); open_topic(3); }
static void m_t4(void)    { GotoFirstMenu(); open_topic(4); }
static void m_t5(void)    { GotoFirstMenu(); open_topic(5); }

struct item { const char *text; unsigned char type; void *p; };
struct menu2 { unsigned char top, bottom; unsigned int left, right; unsigned char flags; struct item i[2]; };
struct menu3 { unsigned char top, bottom; unsigned int left, right; unsigned char flags; struct item i[3]; };
struct menu6 { unsigned char top, bottom; unsigned int left, right; unsigned char flags; struct item i[6]; };

#define IH 14
static struct menu2 mapp = { 14, 14 + 2 * IH, 0, 0, VERTICAL | 2, {
    { "About Veranda...", MENU_ACTION, m_about },
    { "\x1f" "Quit\tCtrl Q", MENU_ACTION, m_quit } } };
static struct menu3 mnav = { 14, 14 + 3 * IH, 0, 0, VERTICAL | 3, {
    { "Table of Contents\tHome", MENU_ACTION, m_toc },
    { "Previous page\tLeft", MENU_ACTION, m_prev },
    { "Next page\tRight", MENU_ACTION, m_next } } };
static struct menu6 mtop = { 14, 14 + 6 * IH, 0, 0, VERTICAL | 6, {
    { "1. Overview & Desktop", MENU_ACTION, m_t0 },
    { "2. Files & Folders", MENU_ACTION, m_t1 },
    { "3. Apps & .PRG.WRAP", MENU_ACTION, m_t2 },
    { "4. Built-in Apps", MENU_ACTION, m_t3 },
    { "5. Wi-Fi & Veranda Dev", MENU_ACTION, m_t4 },
    { "6. Shortcuts & Tips", MENU_ACTION, m_t5 } } };
static struct menu3 mbar = { 0, 14, 0, 0, HORIZONTAL | UN_CONSTRAINED | 3, {
    { "Veranda Help", SUB_MENU, &mapp },
    { "Navigate", SUB_MENU, &mnav },
    { "Topics", SUB_MENU, &mtop } } };

static const char *const barnames[3] = { "Veranda Help", "Navigate", "Topics" };
static const char *const longest[3]  = { "About Veranda...", "Table of Contents\tHome", "5. Wi-Fi & Veranda Dev" };
static unsigned int *const lefts[3]  = { &mapp.left, &mnav.left, &mtop.left };
static unsigned int *const rights[3] = { &mapp.right, &mnav.right, &mtop.right };
static unsigned int barx[3], barl[3];

/*---------------------------------------------------------------- input */
static void press(void)
{
    unsigned int x = mouseXPos, y = mouseYPosW;
    unsigned char h;
    if (mouseData & 0x80)
        return;
    if (y >= TOOL_TOP && y < BODY_TOP) {
        switch (ui_tool_at(tools, NTOOLS, x)) {
        case 0: show_toc(); break;
        case 1: page_prev(); break;
        case 2: page_next(); break;
        case 3: show_about(); break;
        case 4: quit_app(); break;
        }
        return;
    }
    h = ui_hot(x, y);
    if (h >= HOT_TOPIC0 && h < HOT_TOPIC0 + ntopics) {
        open_topic((unsigned char)(h - HOT_TOPIC0));
    } else if (h == HOT_ABOUT) {
        show_about();
    } else if (h == HOT_OK) {
        if (launched_about)
            quit_app();
        else
            show_toc();
    } else if (h == HOT_GOHELP) {
        launched_about = 0;
        show_toc();
    }
}

static void key(void)
{
    unsigned char k = keyData;
    unsigned char m = keyDataMods;

    if (k == 'q' - 96 && (m & (2 | KEYM_ARROW)) == 2) {
        quit_app();
        return;
    }
    if (k == KEY_ESC) {
        if (mode == MODE_PAGE)
            show_toc();
        else if (mode == MODE_ABOUT && !launched_about)
            show_toc();
        else
            quit_app();
        return;
    }
    if (mode == MODE_ABOUT) {
        if (k == 13 || k == ' ') {
            if (launched_about)
                quit_app();
            else
                show_toc();
        } else if (k == 'h' || k == 'H' || k == 't' || k == 'T' || k == KEY_HOME) {
            launched_about = 0;
            show_toc();
        }
        return;
    }
    if (mode == MODE_TOC) {
        if (k >= '1' && k < (unsigned char)('1' + ntopics)) {
            open_topic((unsigned char)(k - '1'));
            return;
        }
        if (k == 'a' || k == 'A') {
            show_about();
            return;
        }
        if (k == 13 || k == ' ') {
            open_topic(sel_topic);
            return;
        }
        if (k == KEY_RIGHT && sel_topic + 1 < ntopics) {
            ++sel_topic;
            render_toc();
        } else if (k == KEY_LEFT && sel_topic > 0) {
            --sel_topic;
            render_toc();
        } else if (k == KEY_DOWN && sel_topic + 2 < ntopics) {
            sel_topic += 2;
            render_toc();
        } else if (k == KEY_UP && sel_topic >= 2) {
            sel_topic -= 2;
            render_toc();
        }
        return;
    }
    /* MODE_PAGE */
    if (k == KEY_RIGHT || k == KEY_PGDN || k == ' ')
        page_next();
    else if (k == KEY_LEFT || k == KEY_PGUP)
        page_prev();
    else if (k == KEY_HOME || k == 't' || k == 'T' || k == 8)
        show_toc();
    else if (k == 'a' || k == 'A')
        show_about();
}

/*---------------------------------------------------------------- test hook */
#ifdef HELP_TEST
static unsigned char test_step = 0;
static unsigned char test_wait = 0;

static void test_tick(void)
{
    if (++test_wait < 6)
        return;
    test_wait = 0;
    if (test_step == 0) {
        LogText("HELP TEST START");
        show_about();
        ChDir("/");
        ExportRect("HELP_ABOUT.BMP", 0, 0, 639, 479, 0x80);
        LogText("HELP SHOT ABOUT");
    } else if (test_step == 1) {
        show_toc();
        ChDir("/");
        ExportRect("HELP_TOC.BMP", 0, 0, 639, 479, 0x80);
        LogText("HELP SHOT TOC");
    } else if (test_step == 2) {
        open_topic(0);
        ChDir("/");
        ExportRect("HELP_P0.BMP", 0, 0, 639, 479, 0x80);
        LogText("HELP SHOT DESKTOP");
    } else if (test_step == 3) {
        open_topic(2);
        page_next();
        ChDir("/");
        ExportRect("HELP_WRAP.BMP", 0, 0, 639, 479, 0x80);
        LogText("HELP SHOT WRAP");
    } else if (test_step == 4) {
        open_topic(4);
        page_next();
        ChDir("/");
        ExportRect("HELP_DEV.BMP", 0, 0, 639, 479, 0x80);
        LogText("HELP SHOT DEV");
    } else if (test_step == 5) {
        open_topic(5);
        ChDir("/");
        ExportRect("HELP_KEYS.BMP", 0, 0, 639, 479, 0x80);
        LogText("HELP SHOT KEYS");
    } else if (test_step == 6) {
        LogText("HELP TEST DONE");
        EnterDeskTop();
        return;
    }
    ++test_step;
}
#endif

static unsigned char is_about_doc(void)
{
    char b[8];
    unsigned char i;
    for (i = 0; i < 6; ++i) {
        char c = (char)dataFileName[i];
        if (c >= 'a' && c <= 'z')
            c -= 32;
        b[i] = c;
        if (!c)
            break;
    }
    b[6] = 0;
    return strcmp(b, "ABOUT") == 0;
}

int main(void)
{
    dispBufferOn = ST_WR_FORE;
    SetPattern(0);
    WRectangle(0, 0, 639, 15);
    theme_load();
    theme_palette();
    ui_window("Veranda Help");
    theme_menus();
    ui_menus(barnames, 3, (unsigned int **)lefts, (unsigned int **)rights,
             longest, &mbar.right, barx, barl);
    DoMenu((void *)&mbar, 0);

    guide_ok = load_index();
    launched_about = is_about_doc();
    if (launched_about)
        show_about();
    else
        show_toc();

    otherPressVec = VR_FN(press);
    keyVector = VR_FN(key);
#ifdef HELP_TEST
    appMain = VR_FN(test_tick);
#endif
    return 0;
}
