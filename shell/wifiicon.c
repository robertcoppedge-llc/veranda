/* Veranda shell: the menu bar's Wi-Fi icon.
   The kernel records where it sits (one card left of the speaker). This
   draws it, and asks the modem (ATI) when the desktop starts, when the
   pointer comes onto it, when it is clicked, and again while the desktop
   is up so a join or a drop (at start, or from something else later)
   changes the picture. That later check is about once a second and a half,
   and only while the desktop has the machine, so a program that has the
   modem open is left alone. The name is a small label under the icon.
   ICON.TST in the system data folder is the smoke test: the pointer
   goes onto the icon, then the button. */
#include <veranda.h>
#include <string.h>
#include "shell.h"
#pragma code-name ("OVERLAY20")
#pragma rodata-name ("OVL20RO")
#pragma bss-name ("OVL20BSS")

#ifndef DN_WIFI
#define DN_WIFI 4
#endif
#define SP_WIFI 0x81            /* kernel.inc: SysPrefs, bank S's WifiCmd */

extern unsigned int wifiX;
extern unsigned char wifiBtn;
void wifi_src(void);
unsigned int __fastcall__ wifi_rx(unsigned char *buf);
unsigned char wifi_tick(void);
unsigned char shell_startapp(const char *dir);

static void tip_hide(void);
static void tip_show(unsigned int ix, const char *s);
static unsigned char hot, tipOn, drove, link, held, up, lastTick;
static unsigned int tipL, tipT, tipR, tipB, atx;
static unsigned char raw[192];

/* 16 x 15 compacted. The arcs, and the same arcs crossed out. */
static const unsigned char iconOn[31] = {
    0x80 + 30,
    0x00, 0x00, 0x03, 0xc0, 0x0c, 0x30, 0x10, 0x08, 0x20, 0x04,
    0x03, 0xc0, 0x04, 0x20, 0x08, 0x10, 0x03, 0xc0, 0x04, 0x20,
    0x03, 0xc0, 0x01, 0x80, 0x01, 0x80, 0x00, 0x00, 0x00, 0x00
};
static const unsigned char iconOff[31] = {
    0x80 + 30,
    0x00, 0x00, 0x03, 0xc6, 0x0c, 0x3c, 0x10, 0x18, 0x20, 0x34,
    0x03, 0xe0, 0x04, 0xe0, 0x09, 0x90, 0x03, 0xc0, 0x06, 0x20,
    0x0f, 0xc0, 0x19, 0x90, 0x31, 0x90, 0x00, 0x00, 0x00, 0x00
};

static void launch(void)
{
    unsigned char st;
    tip_hide();
    mouseSource = 0;
    wifiBtn = 0;
    held = 0;
    LogText("WIFI ICON CLICK");
    strcpy(tmp, "Veranda Wi-Fi");
    st = shell_startapp("/VERANDA/APPS/Internet");
    if (st) {
        strcpy(msg, "WIFI ICON FAIL ");
        num(st, msg + 15);
        LogText(msg);
        shell_say("Veranda Wi-Fi did not start.");
    }
}

/* st 1: joined. x 0: the clock has not left room for it. */
static void paint(unsigned char st, unsigned int x)
{
    unsigned char i;
    const unsigned char *p;
    if (!x || x >= screenWidth)
        return;
    dispBufferOn = (unsigned char)(ST_WR_FORE | ST_WR_BACK);
    if (atx && up != 0xff && atx != x) {
        SetPattern(0);
        WRectangle(atx, 0, atx + 15, 14);
    }
    up = st;
    atx = x;
    p = st == 1 ? iconOn : iconOff;
    for (i = 0; i < 31; i++)
        tileBuf[i] = p[i];
    WBitmapUp(tileBuf, (unsigned char)(x >> 3), 2, 0, 15);
}

static unsigned char parse(char *ssid)
{
    unsigned char saw = 0, st = 0, n;
    char *p, *e, *paren, *end;
    ssid[0] = 0;
    p = (char *)raw;
    while (*p) {
        e = p;
        while (*e && *e != 13 && *e != 10)
            e++;
        end = e;
        if (*end) {
            *end = 0;
            end++;
            while (*end == 13 || *end == 10)
                end++;
        }
        if (p[0] == 'A' && p[1] == 'T')
            ;
        else if (!strcmp(p, "OK") || !strcmp(p, "ERROR"))
            saw = 1;
        else if (!strncmp(p, "CONNECTED TO ", 13)) {
            paren = strrchr(p + 13, '(');
            if (paren && paren > p + 13) {
                n = (unsigned char)(paren - 1 - (p + 13));
                if (n > 32)
                    n = 32;
                memcpy(ssid, p + 13, n);
                ssid[n] = 0;
                st = 1;
                saw = 1;
            }
        } else if (!strncmp(p, "ERROR ON ", 9) || !strcmp(p, "INITIALIZED")) {
            st = 0;
            ssid[0] = 0;
            saw = 1;
        }
        p = end;
    }
    return saw ? st : 2;
}

/* 1 joined, 0 not, 2 no answer. n is wifi_rx's: high byte $FF, or a short
   count, means no answer. The kernel keeps joined or not, and the name. */
static unsigned char settle(unsigned int n, char *ssid)
{
    unsigned char st, b[36];
    if ((n >> 8) == 0xFF || (unsigned char)n < 8) {
        ssid[0] = 0;
        st = 2;
    } else {
        raw[(unsigned char)n] = 0;
        st = parse(ssid);
    }
    b[0] = 0;
    b[1] = st == 1;
    b[2] = 0;
    if (st == 1)
        strcpy((char *)b + 2, ssid);
    SysPrefs(SP_WIFI, b);
    return st;
}

static unsigned char ask(char *ssid)
{
    return settle(wifi_rx(raw), ssid);
}

/* where the icon sits, from the kernel */
static unsigned int place(void)
{
    unsigned char b[40];
    b[0] = 1;
    SysPrefs(SP_WIFI, b);
    return b[1] | (unsigned int)b[2] << 8;
}

/* the picture follows st. force: draw even when it already shows that. */
static void show(unsigned char st, unsigned char force)
{
    unsigned int x = place();
    if (force)
        up = 0xFF;
    link = st == 1;
    paint(st, x);
}

/* a later answer says something else than the picture: draw it, and say so */
static void follow(unsigned char st, const char *ssid)
{
    const char *tip;
    if ((st == 1) == (up == 1) && up != 0xFF)
        return;
    show(st, 0);
    if (st == 1) {
        strcpy(msg, "WIFI ICON NOW JOINED ");
        strcat(msg, ssid);
    } else if (st == 2)
        strcpy(msg, "WIFI ICON NOW NONE");
    else
        strcpy(msg, "WIFI ICON NOW DOWN");
    LogText(msg);
    if (!hot)
        return;
    tip = st == 1 ? ssid : st == 2 ? "No modem" : "Not connected";
    tip_show(place(), tip);
}

static void tip_hide(void)
{
    if (!tipOn)
        return;
    dispBufferOn = ST_WR_FORE;
    WRecoverRectangle(tipL, tipT, tipR, tipB);
    dispBufferOn = ST_WR_FORE | ST_WR_BACK;
    tipOn = 0;
}

static void tip_show(unsigned int ix, const char *s)
{
    unsigned int w = 0, x, r;
    const char *p;
    if (!s[0])
        s = "Not connected";
    for (p = s; *p; p++)
        w += GetCharWidth(*p);
    x = ix;
    r = x + w + 7;
    if (r >= screenWidth) {
        r = screenWidth - 1;
        x = r > w + 7 ? r - (w + 7) : 0;
    }
    tip_hide();
    tipL = x;
    tipT = 17;
    tipR = r;
    tipB = 30;
    dispBufferOn = ST_WR_FORE;
    SetPattern(0);
    WRectangle(tipL, tipT, tipR, tipB);
    WFrameRectangle(0xFF, tipL, tipT, tipR, tipB);
    WPutString((char *)s, tipL + 3, tipT + 2 + baselineOffset);
    dispBufferOn = ST_WR_FORE | ST_WR_BACK;
    tipOn = 1;
}

/* a file in the system data folder. The path is copied to main RAM:
   FOpen runs from another bank, and this overlay's strings are not
   there. */
static unsigned char mark(const char *name)
{
    unsigned char h, r = 0;
    strcpy(msg, "//VERANDA/.SYSTEM/:");
    strcat(msg, name);
    h = FOpen(msg, 'r');
    if (h >= 2 && h <= 9) {
        FClose(h);
        r = 1;
    }
    return r;
}

static void report(unsigned char st, const char *ssid)
{
    unsigned char b[40];
    unsigned int x;
    if (st == 1) {
        strcpy(msg, "WIFI ICON JOINED ");
        strcat(msg, ssid);
    } else if (st == 2)
        strcpy(msg, "WIFI ICON NONE");
    else
        strcpy(msg, "WIFI ICON DOWN");
    LogText(msg);
    b[0] = 1;
    SysPrefs(SP_WIFI, b);
    x = b[1] | (unsigned int)b[2] << 8;
    link = st == 1;
    paint(st, x);
    strcpy(msg, "WIFI ICON AT ");
    num(x, msg + 13);
    LogText(msg);
    if (x && mark("ICON.TST")) {
        wifiX = x + 8;
        wifiBtn = 0;
        mouseSource = (unsigned int)wifi_src;
    }
}

void wifi_boot(void)
{
    char ssid[33];
    report(ask(ssid), ssid);
    lastTick = wifi_tick();
    /* the icon smoke's DUMP.TST: leave, so x16emu writes dump.bin
       (the two reads are the emulator's signature; hardware has neither) */
    if (mark("DUMP.TST") &&
        *(volatile unsigned char *)0x9FBE == '1' &&
        *(volatile unsigned char *)0x9FBF == '6') {
        *(volatile unsigned char *)0x9FB4 = 1;
        asm("jmp $FFFF");
    }
}

/* while the desktop is up, ask again so a join or a drop changes the picture.
   Not every pass: about once a second and a half, and not during a drag
   or an open menu. */
static void later(unsigned char quiet)
{
    char ssid[33];
    if (quiet || menuNumber)
        return;
    if ((unsigned char)(wifi_tick() - lastTick) < 90)
        return;
    lastTick = wifi_tick();
    follow(ask(ssid), ssid);
}

void wifi_idle(unsigned char quiet)
{
    unsigned char st;
    unsigned int x;
    char ssid[33];
    const char *tip;
    if (deskNote == DN_WIFI) {
        deskNote = 0;
        launch();
        return;
    }
    x = place();
    if (up != 0xFF)
        paint(up, x);
    if ((mouseButtons & 1) && !held && x && mouseYPosW < 16 &&
        mouseXPos >= x && mouseXPos < x + 16) {
        held = 1;
        launch();
        return;
    }
    held = mouseButtons & 1;
    if (quiet || menuNumber || mouseYPosW >= 16) {
        if (hot) {
            hot = 0;
            tip_hide();
        }
        later(quiet);
        return;
    }
    if (!x || mouseXPos < x || mouseXPos >= x + 16) {
        if (hot) {
            hot = 0;
            tip_hide();
        }
        later(quiet);
        return;
    }
    if (!hot) {
        hot = 1;
        st = ask(ssid);
        lastTick = wifi_tick();
        show(st, 1);
        tip = st == 1 ? ssid : st == 2 ? "No modem" : "Not connected";
        tip_show(x, tip);
        strcpy(msg, "WIFI ICON HOVER ");
        strcat(msg, tip);
        LogText(msg);
        if (mouseSource && !drove) {
            drove = 1;
            wifiBtn = 1;
        }
    }
    later(quiet);
}
