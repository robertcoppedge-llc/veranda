/* Veranda Wi-Fi (branch robert/wifi). Scaffold made with the Veranda SDK's
   tools/newapp.py from its template/c, which is MIT licensed:
   Copyright (c) 2026 Marcin Spoczynski (see LICENSE at the top of the tree).
   Our changes: MIT, Copyright (c) 2026 Robert Coppedge. */
/* Veranda Wi-Fi: a Veranda program in C, from the SDK's template.

   It shows the parts most programs need:
     - a window with a title band, a close box and a status bar (vrwin.h)
     - a menu bar: "Veranda Wi-Fi" (About, Quit) and "File" (New, Open, Save)
     - drawing: a coloured banner, and a dot wherever you click
     - the standard Open and Save dialog (vrchoose.h), saving safely
       (vrsave.h) and an alert with the program's icon (vralert.h)

   How a Veranda program runs: main() sets things up and RETURNS. From then
   on Veranda's main loop calls the functions the program gave it: a menu
   item's function, otherPressVec (a click), keyVector (a key). The SDK's
   docs/GUIDE.md explains more; docs/API.md lists every call. */
#include <string.h>
#include <stdlib.h>
#include <veranda.h>            /* the system's calls and variables */
#include <vr.h>                 /* VR_FN: a C function for a vector */
#include <theme.h>              /* the colours of the Veranda look */
#include <vrwin.h>              /* the window */
#include <vrchoose.h>           /* the Open and Save dialog */
#include <vrsave.h>             /* saving safely */
#include <vralert.h>            /* alerts */
#include <vrpath.h>             /* vr_home: start in the Documents folder */

#define APP_NAME "Veranda Wi-Fi"

/* the program's icon in black and white for its alerts: alerticon.c,
   which the Makefile writes from icon.txt */
extern const unsigned char vr_icon[128];

/*---------------------------------------------------------------
  The document: up to 200 dots. Its file: "DOT1", the count, then
  each dot's x and y (2 bytes each, low byte first).
 ---------------------------------------------------------------*/
#define MAXDOTS 200
struct dot { unsigned int x, y; };
static struct dot dots[MAXDOTS];
unsigned char ndots;
static char docname[VRF_NAME + 1];      /* its file's name; "" untitled */
static const char magic[4] = { 'D', 'O', 'T', '1' };

/*---------------------------------------------------------------
  The window: places and sizes in cards (8 x 8 pixels; the screen is
  80 x 60). Left, top, width, height, toolbar rows, status bar rows,
  flags.
 ---------------------------------------------------------------*/
static struct vrwin win = { 6, 4, 68, 52, 0, 2, VW_CLOSE | VW_FRAME | VW_SHADOW };
static unsigned int left, right, top, bottom;   /* its body, in pixels */
#define BANNER_ROWS 4                           /* card rows */

static void draw_dot(unsigned int x, unsigned int y)
{
    SetPattern(1);                      /* pattern 1: the ink */
    WRectangle(x - 3, y - 2, x + 3, y + 2);
    WRectangle(x - 2, y - 3, x + 2, y + 3);
}

static void show_status(void)
{
    static char count[24];
    utoa(ndots, count, 10);
    strcat(count, ndots == 1 ? " dot" : " dots");
    vr_win_status(&win, docname[0] ? docname : "Untitled", count);
}

/* the window's body: the banner, the dots */
static void draw_body(void)
{
    unsigned char i, row = (top >> 3) + 1;
    SetPattern(0);                      /* pattern 0: the paper */
    WRectangle(left, top, right, bottom);
    /* the banner: cards coloured yellow (the colour map; none in the
       Classic theme), text over them */
    theme_rect(win.x + 1, win.w - 2, row, BANNER_ROWS, YELLOW);
    UseFont(FONT_UI);
    currentMode = SET_BOLD;
    WPutString("Hello from C on Veranda", left + 16, row * 8 + 14);
    currentMode = 0;
    WPutString("Click in the window to draw a dot. File > Save keeps them.", left + 16, row * 8 + 26);
    UseSystemFont();
    for (i = 0; i < ndots; ++i)
        draw_dot(dots[i].x, dots[i].y);
    show_status();
}

/*---------------------------------------------------------------
  Files. save_to and open_from work in the current folder, which the
  dialog has made the one the user chose.
 ---------------------------------------------------------------*/
#define TEMP "~APP.TMP"                 /* written first, then renamed */

/* 0: saved */
unsigned char save_to(const char *name)
{
    unsigned char h, e;
    h = FOpen(TEMP, 'w');
    if (h < 2)                          /* a handle is 2 or more */
        return 1;
    FWrite(h, (void *)magic, 4);
    FWrite(h, &ndots, 1);
    FWrite(h, dots, ndots * sizeof(struct dot));
    FClose(h);
    /* the new file takes the name; the old one goes only after that */
    e = vr_commit(TEMP, name);
    if (e != VC_OK) {
        vr_alert(VA_OK, "The dots were not saved.", vr_commit_text(e));
        return 1;
    }
    strcpy(docname, name);
    appUnsaved = 0;                     /* nothing left to save */
    return 0;
}

/* 0: opened */
unsigned char open_from(const char *name)
{
    static char head[4];
    unsigned char h, n = 0, ok = 0;
    h = FOpen((void *)name, 'r');
    if (h < 2)
        return 1;
    if (FRead(h, head, 4) == 4 && memcmp(head, magic, 4) == 0
        && FRead(h, &n, 1) == 1 && n <= MAXDOTS
        && FRead(h, dots, n * sizeof(struct dot)) == n * sizeof(struct dot))
        ok = 1;
    FClose(h);
    if (!ok) {                          /* (the dots may be half read: start again) */
        ndots = 0;
        docname[0] = 0;
        appUnsaved = 0;
        vr_alert(VA_OK, "This is not a file of dots.", APP_NAME " opens the files it saves.");
        return 1;
    }
    ndots = n;
    strcpy(docname, name);
    appUnsaved = 0;
    return 0;
}

static char pick[VRF_NAME + 1];         /* the name the dialog gives */

/* File > Save: the dialog, then the file. 0: saved */
static unsigned char save(void)
{
    unsigned char h, there;
    strcpy(pick, docname[0] ? docname : "Dots.dot");
    vr_file_types = "Dots:DOT";         /* the dialog's type filter */
    if (!vr_file(VRF_SAVE, "Save the dots", pick))
        return 1;                       /* cancelled */
    h = FOpen(pick, 'r');               /* there already? ask first */
    if (h >= 2) {
        there = dosStatus < 20;         /* (the card's status: 20 and up an error, as "not found") */
        FClose(h);
        if (there && strcmp(pick, docname) != 0 && vr_ask_replace(pick) != YES)
            return 1;
    }
    return save_to(pick);
}

/* work not saved: ask. 1: go on (saved, or not wanted) */
static unsigned char may_drop(void)
{
    if (!(appUnsaved & 0x80))
        return 1;
    switch (vr_alert(VA_YNC, "Save the dots first?", "If you don't, they are lost.")) {
    case YES: return save() == 0;
    case NO:  return 1;
    default:  return 0;                 /* Cancel */
    }
}

/*---------------------------------------------------------------
  The menus: tables in GEOS's layout. A menu: its rectangle (top,
  bottom, left, right; the desktop places a sub menu under its item),
  the flags and item count, then the items: text, kind, function or
  sub menu. "\t" puts a key at the right; "\x1f" a line above.
 ---------------------------------------------------------------*/
static void m_about(void), m_quit(void), m_new(void), m_open(void), m_save(void);

struct item  { const char *text; unsigned char kind; void *p; };
struct menu2 { unsigned char top, bottom; unsigned int left, right; unsigned char flags; struct item i[2]; };
struct menu3 { unsigned char top, bottom; unsigned int left, right; unsigned char flags; struct item i[3]; };

/* widths: wide enough for the longest item (make them wider if you add longer ones) */
static struct menu2 app_menu = { 14, 14 + 2 * 14, 0, 150, VERTICAL | 2, {
    { "About " APP_NAME "...", MENU_ACTION, m_about },
    { "\x1f" "Quit\tCtrl Q", MENU_ACTION, m_quit } } };
static struct menu3 file_menu = { 14, 14 + 3 * 14, 0, 120, VERTICAL | 3, {
    { "New\tCtrl N", MENU_ACTION, m_new },
    { "Open...\tCtrl O", MENU_ACTION, m_open },
    { "Save...\tCtrl S", MENU_ACTION, m_save } } };
static const char *const bar_names[2] = { APP_NAME, "File" };
static struct menu2 bar = { 0, 14, 0, 0, HORIZONTAL | UN_CONSTRAINED | 2, {
    { APP_NAME, SUB_MENU, &app_menu },
    { "File", SUB_MENU, &file_menu } } };

/* each action first closes the menu (GotoFirstMenu): the dialogs need it */
static void m_about(void)
{
    GotoFirstMenu();
    vr_alert(VA_OK, APP_NAME " 1.0", "Made with the Veranda SDK's C template.");
}

static void m_quit(void)
{
    GotoFirstMenu();
    if (may_drop())
        EnterDeskTop();                 /* back to the desktop */
}

static void m_new(void)
{
    GotoFirstMenu();
    if (!may_drop())
        return;
    ndots = 0;
    docname[0] = 0;
    appUnsaved = 0;
    draw_body();
}

static void m_open(void)
{
    GotoFirstMenu();
    if (!may_drop())
        return;
    pick[0] = 0;
    vr_file_types = "Dots:DOT";
    if (vr_file(VRF_OPEN, "Open dots", pick))
        open_from(pick);
    draw_body();
}

static void m_save(void)
{
    GotoFirstMenu();
    save();
    show_status();
}

/*---------------------------------------------------------------
  The mouse and the keys
 ---------------------------------------------------------------*/
void add_dot(unsigned int x, unsigned int y)
{
    if (ndots == MAXDOTS)
        return;
    dots[ndots].x = x;
    dots[ndots].y = y;
    ++ndots;
    draw_dot(x, y);
    appUnsaved = 0x80;                  /* bit 7: work not saved */
    show_status();
}

/* a press or a release of the button anywhere but the menus */
static void press(void)
{
    unsigned int x = mouseXPos, y = mouseYPosW;
    if (mouseData & 0x80)               /* bit 7: a release */
        return;
    switch (vr_win_hit(&win, x, y)) {
    case VW_XCLOSE:                     /* the close box */
        m_quit();
        break;
    case VW_BODY:                       /* below the banner, inside the edge */
        if (y > (((top >> 3) + 1 + BANNER_ROWS) << 3) + 4 && y < bottom - 4
            && x > left + 4 && x < right - 4)
            add_dot(x, y);
        break;
    }
}

/* a key: keyData; keyDataMods says Ctrl (2) and arrow keys (KEYM_ARROW) */
static void key(void)
{
    if ((keyDataMods & (2 | KEYM_ARROW)) != 2)
        return;                         /* only Ctrl + a letter here */
    switch (keyData & 0x1F) {
    case 'Q' & 0x1F: m_quit(); break;
    case 'N' & 0x1F: m_new(); break;
    case 'O' & 0x1F: m_open(); break;
    case 'S' & 0x1F: m_save(); break;
    }
}

int main(void)
{
    vr_home(r0L);                       /* (r0L: how it was started) the first Open and Save in Documents */
    vr_alert_icon = vr_icon;

    theme_load();                       /* the user's colours, light or dark */
    theme_palette();
    SetPattern(0);
    WRectangle(0, 0, 639, 479);
    theme_rect(0, 80, 2, 58, theme.desk);       /* the desktop colour */
    vr_win(&win, APP_NAME);
    left = win.x * 8 + 1;
    right = (win.x + win.w) * 8 - 2;
    top = vr_win_top(&win);
    bottom = vr_win_bottom(&win);
    draw_body();

    theme_menus();                      /* the menu bar in the Veranda look */
    bar.right = vr_bar_end(bar_names, 2);
    DoMenu((void *)&bar, 0);
    otherPressVec = VR_FN(press);
    keyVector = VR_FN(key);
    LogText("VERANDA WIFI RUNNING");      /* the emulator's console; nothing on hardware */
    return 0;                           /* Veranda's main loop takes over */
}
