/* Veranda Wi-Fi (branch wifi): the Wi-Fi card's modem set up from
   Veranda. Scan (ATW), join (ATW"SSID,PASSWORD"), a network typed by name
   (hidden ones), known networks in /VERANDA/.SYSTEM/WIFI.LST, saved in the
   modem (AT&W, at 115200: the rate the card starts at), status (ATI, ATI2).

   Made from the Veranda SDK's template/c with tools/newapp.py; the template
   is MIT licensed, Copyright (c) 2026 Marcin Spoczynski (LICENSE at the top
   of the tree). The serial set-up follows apps/about/about.c's modem
   question and sdk/lib/vrser.h (same licence and author). Everything else:
   MIT, Copyright (c) 2026 Robert Coppedge. Written with AI assistance. */
#include <string.h>
#include <stdlib.h>
#include <veranda.h>
#include <vr.h>
#include <theme.h>
#include <vrwin.h>
#include <vralert.h>
#include <vrpath.h>
#include <vrser.h>
#include "wparse.h"

#define APP_NAME "Veranda Wi-Fi"
extern const unsigned char vr_icon[128];

/*---------------------------------------------------------------- state */
#define MAXNET 14
struct net { char ssid[WP_SSID + 1]; int rssi; unsigned char lock; };
static struct net nets[MAXNET];
static unsigned char nnet, sel;

#define MAXKNOWN 8
static char kssid[MAXKNOWN][WP_SSID + 1];
static char kpw[MAXKNOWN][WP_PW + 1];
static unsigned char nknown;

static char fw[40];                     /* the firmware's line */
static char cur_ssid[WP_SSID + 1], cur_ip[16];
static unsigned char wstate;            /* WP_JOINED, WP_FAILED, WP_NONE, 0 unknown */
static char msg[80];

/* the modem */
enum { M_OFF, M_SYNC, M_IDLE, M_WAIT, M_BAUD };
static unsigned char mst, bank, uart;
static char q[6][80];                   /* the commands to send */
static unsigned char qn, qi;
static unsigned int t0, tmax;
static unsigned char rx[64];
static char nl[100];
static unsigned char nlen, sreply;
static char join_ssid[WP_SSID + 1], join_pw[WP_PW + 1];
static unsigned char job;               /* what the queue is for */
enum { J_NONE, J_START, J_SCAN, J_JOIN, J_SAVE, J_STATUS, J_RECONN };

/* what the program does by itself, so the card is on the network without the user doing it again:
   - a join is saved in the modem at once (AT&W), so the modem joins at power-on (a join alone is only
     in the modem's memory: Zimodem writes its settings only with AT&W);
   - at the start, a saved network that is not up yet (the modem is still connecting after power-on)
     is looked at again a few times, then reconnected (ATC);
   - with no network in the modem, or a reconnect that failed, the strongest known network in range
     is joined (WIFI.LST has its password). */
#ifndef RECHK_FRAMES
#define RECHK_FRAMES 180                /* 3 s between two looks */
#endif
#define RECHK_TRIES 3
static unsigned char rechk;             /* looks left before the reconnect */
static unsigned int t_rechk;
static unsigned char auto_scan;         /* the scan in progress is for joining a known network */
static unsigned char auto_save;         /* a join just worked: save it */
static unsigned char auto_next, auto_pick, tried_conn, tried_scan, boot_auto;

/* text entry in the window */
enum { E_NONE, E_SSID, E_PW };
static unsigned char entry, showpw;
static char ebuf[WP_PW + 1];
static unsigned char elen;

/*---------------------------------------------------------------- window */
static struct vrwin win = { 6, 4, 68, 52, 0, 2, VW_CLOSE | VW_FRAME | VW_SHADOW };
static unsigned int left, right, top, bottom;
#define ROWY(i) (top + 40 + (i) * 14)

static void text(const char *s, unsigned int x, unsigned int y)
{
    WPutString((void *)s, x, y);
}

static void clear(unsigned int y0, unsigned int y1)
{
    SetPattern(0);
    WRectangle(left + 1, y0, right - 1, y1);
}

static void draw_status(void)
{
    static char l[80], r[40];
    if (!uart)
        strcpy(l, "No serial card found");
    else if (mst == M_SYNC)
        strcpy(l, "Looking for the modem...");
    else if (wstate == WP_JOINED) {
        strcpy(l, "Joined: ");
        strcat(l, cur_ssid);
        strcat(l, " (");
        strcat(l, cur_ip);
        strcat(l, ")");
    } else if (wstate == WP_FAILED) {
        strcpy(l, "Not joined: ");
        strcat(l, cur_ssid);
    } else if (wstate == WP_NONE)
        strcpy(l, "No network set in the modem");
    else
        strcpy(l, "Wi-Fi state not known yet");
    strcpy(r, fw[0] ? fw : "modem ?");
    vr_win_status(&win, l, r);
}

static void draw_list(void)
{
    static char row[64];
    unsigned char i, b, k;
    UseFont(FONT_UI);
    clear(ROWY(0) - 11, ROWY(MAXNET) - 8);
    if (!nnet)
        text("No networks listed yet. S scans (hidden networks are never listed: H types a name).", left + 12, ROWY(0));
    for (i = 0; i < nnet; ++i) {
        row[0] = i == sel ? '>' : ' ';
        row[1] = ' ';
        row[2] = 0;
        strcat(row, nets[i].ssid);
        text(row, left + 12, ROWY(i));
        strcpy(row, "[");
        b = wp_bars(nets[i].rssi);
        for (k = 0; k < 4; ++k)
            strcat(row, k < b ? "|" : ".");
        strcat(row, "]  ");
        itoa(nets[i].rssi, row + strlen(row), 10);
        strcat(row, " dBm");
        text(row, left + 300, ROWY(i));
        text(nets[i].lock ? "locked" : "open", left + 420, ROWY(i));
        for (k = 0; k < nknown; ++k)
            if (!strcmp(kssid[k], nets[i].ssid))
                text("known", left + 480, ROWY(i));
    }
    UseSystemFont();
}

static void draw_msg(void)
{
    static char l[90];
    unsigned char i;
    UseFont(FONT_UI);
    clear(bottom - 44, bottom - 2);
    if (entry) {
        strcpy(l, entry == E_SSID ? "Network name: " : "Password: ");
        i = (unsigned char)strlen(l);
        if (entry == E_PW && !showpw) {
            memset(l + i, '*', elen);
            l[i + elen] = 0;
        } else
            strcat(l, ebuf);
        strcat(l, "_");
        currentMode = SET_BOLD;
        text(l, left + 12, bottom - 30);
        currentMode = 0;
        text(entry == E_PW ? "Return joins, Esc cancels, F1 shows or hides the password" : "Return goes on, Esc cancels", left + 12, bottom - 16);
    } else {
        text(msg, left + 12, bottom - 30);
        text("S scan  Return join  H hidden name  R reconnect  W save  I status  Q quit", left + 12, bottom - 16);
    }
    UseSystemFont();
}

static void draw_body(void)
{
    SetPattern(0);
    WRectangle(left, top, right, bottom);
    UseFont(FONT_UI);
    currentMode = SET_BOLD;
    text("Wi-Fi networks", left + 12, top + 16);
    currentMode = 0;
    text("The card uses 2.4 GHz only. Hidden networks are not listed.", left + 140, top + 16);
    UseSystemFont();
    draw_list();
    draw_msg();
    draw_status();
}

static void say(const char *s)
{
    strncpy(msg, s, sizeof msg - 1);
    msg[sizeof msg - 1] = 0;
    draw_msg();
#ifdef WIFI_TEST
    LogText((void *)msg);
#endif
}

/*---------------------------------------------------------------- known networks */
static const char kname[] = "WIFI.LST";

static void known_load(void)
{
    static char buf[800];
    unsigned char h;
    unsigned int n, i, s;
    nknown = 0;
    vr_cd(VR_DATA);
    h = FOpen((void *)kname, 'r');
    if (h < 2)
        return;
    n = FRead(h, buf, sizeof buf - 1);
    FClose(h);
    if (n > sizeof buf - 1)
        return;
    buf[n] = 0;
    for (i = s = 0; i <= n && nknown < MAXKNOWN; ++i)
        if (buf[i] == 13 || buf[i] == 10 || buf[i] == 0) {
            buf[i] = 0;
            if (wp_known(buf + s, kssid[nknown], kpw[nknown]))
                ++nknown;
            s = i + 1;
        }
}

static void known_save(void)
{
    unsigned char h, i;
    vr_cd(VR_DATA);
    h = FOpen((void *)kname, 'w');
    if (h < 2) {
        say("WIFI.LST could not be written.");
        return;
    }
    for (i = 0; i < nknown; ++i) {
        FWrite(h, kssid[i], strlen(kssid[i]));
        FWrite(h, "|", 1);
        FWrite(h, kpw[i], strlen(kpw[i]));
        FWrite(h, "\r\n", 2);
    }
    FClose(h);
}

static void known_add(const char *s, const char *p)
{
    unsigned char i;
    for (i = 0; i < nknown; ++i)
        if (!strcmp(kssid[i], s))
            break;
    if (i == nknown) {
        if (nknown == MAXKNOWN) {               /* the oldest goes */
            memmove(kssid[0], kssid[1], sizeof kssid[0] * (MAXKNOWN - 1));
            memmove(kpw[0], kpw[1], sizeof kpw[0] * (MAXKNOWN - 1));
            i = MAXKNOWN - 1;
        } else
            ++nknown;
    }
    strcpy(kssid[i], s);
    strcpy(kpw[i], p);
    known_save();
}

static const char *known_pw(const char *s)
{
    unsigned char i;
    for (i = 0; i < nknown; ++i)
        if (!strcmp(kssid[i], s))
            return kpw[i];
    return 0;
}

/*---------------------------------------------------------------- the modem */
static void sendstr(const char *s)
{
    while (*s)
        ser_byte(*s++);
}

static void next_cmd(void);

static void start_job(unsigned char j)
{
    job = j;
    qi = 0;
    next_cmd();
}

static void add(const char *s)
{
    strcpy(q[qn++], s);
}

static void job_done(unsigned char ok);

/* baud/100 from "ATB115200". The last two zeros are the command's suffix.
   921600 does not fit in an int, so those two digits are left off. */
static unsigned int atb_b100(const char *c)
{
    const char *p = c + 3, *e = p;
    unsigned int v = 0;
    while (*e >= '0' && *e <= '9')
        ++e;
    if ((unsigned int)(e - p) < 3)
        return 576;
    e -= 2;
    while (p < e) {
        v = (unsigned int)(v * 10 + (unsigned char)(*p - '0'));
        ++p;
    }
    return v ? v : 576;
}

static void next_cmd(void)
{
    const char *c;
    if (qi == qn) {
        qn = qi = 0;
        mst = M_IDLE;
        job_done(1);
        return;
    }
    c = q[qi++];
    nlen = 0;
    t0 = ser_frames;
    tmax = 180;
    if (c[2] == 'W' || c[2] == 'C')
        tmax = 900;                     /* a scan or a join: the modem is busy for seconds */
    sendstr(c);
    ser_byte(13);
    if (c[2] == 'B') {                  /* a new rate: the UART follows once the command has left */
        unsigned int b100 = atb_b100(c);
        while (!ser_sent())
            ;
        ser_fast = b100 >= 9216 ? 4 : b100 >= 4608 ? 3 : b100 >= 2304 ? 2 : 1;
        ser_setdiv(ser_div(SER_X14, b100));
        mst = M_BAUD;
        tmax = 60;
        return;
    }
    mst = M_WAIT;
}

static void line_in(void)
{
    char s[WP_SSID + 1], ip[16];
    int r;
    unsigned char l, k;
    nl[nlen] = 0;
    if (!nlen)
        return;
    if (mst == M_SYNC) {
        k = !strcmp(nl, "OK") ? 1 : !strcmp(nl, "ERROR") ? 2 : 0;
        if (k)
            sreply = k;                 /* (handed to ser_sync_tick once a pass) */
        return;
    }
    if (mst != M_WAIT)
        return;
    if (!strcmp(nl, "OK")) {
        next_cmd();
        return;
    }
    if (!strcmp(nl, "ERROR")) {
        qn = qi = 0;
        mst = M_IDLE;
        job_done(0);
        return;
    }
    if (nl[0] == 'A' && nl[1] == 'T')
        return;                         /* an echo */
    if (!strncmp(nl, "Zimodem", 7)) {
        strncpy(fw, nl, sizeof fw - 1);
        return;
    }
    if ((k = wp_banner(nl, s, ip)) != 0) {
        wstate = k;
        strcpy(cur_ssid, s);
        strcpy(cur_ip, ip);
        return;
    }
    if (job == J_SCAN && nnet < MAXNET && wp_scan(nl, nets[nnet].ssid, &r, &l)) {
        nets[nnet].rssi = r;
        nets[nnet].lock = l;
        ++nnet;
        return;
    }
    if (q[qi - 1][2] == 'I' && q[qi - 1][3] == '2' && nl[0] >= '0' && nl[0] <= '9')
        strncpy(cur_ip, nl, sizeof cur_ip - 1);
}

/* the list sorted by signal, strongest first */
static void sort_nets(void)
{
    unsigned char i, j;
    struct net t;
    for (i = 1; i < nnet; ++i)
        for (j = i; j > 0 && nets[j].rssi > nets[j - 1].rssi; --j) {
            t = nets[j];
            nets[j] = nets[j - 1];
            nets[j - 1] = t;
        }
}

static void test_step(void);
static void do_save(void);
static void do_scan(void);
static void do_join(const char *s, const char *p);
static unsigned char ready(void);

/* the strongest network in the last scan that WIFI.LST has a password for: join it; 1 if started */
static unsigned char auto_known(void)
{
    unsigned char i;
    const char *p;
    for (i = 0; i < nnet; ++i) {
        p = known_pw(nets[i].ssid);
        if (p) {
            sel = i;
            draw_list();
            do_join(nets[i].ssid, p);
            return job != J_NONE;
        }
    }
    if (nknown) {                       /* none listed: a hidden network is never in a scan, so try the newest one by name */
        say("Trying the last known network by name...");
        do_join(kssid[nknown - 1], kpw[nknown - 1]);
        return job != J_NONE;
    }
    return 0;
}

static void job_done(unsigned char ok)
{
    static char m[80];
    switch (job) {
    case J_START:
    case J_STATUS:
        t_rechk = 0;
        if (!ok) {
            say("The modem did not answer the status commands.");
            rechk = 0;
        } else if (wstate == WP_JOINED) {
            strcpy(m, "Already joined: ");
            strcat(m, cur_ssid);
            strcat(m, " (");
            strcat(m, cur_ip);
            strcat(m, ").");
            say(m);
            rechk = 0;
        } else if (wstate == WP_FAILED && rechk) {
            strcpy(m, cur_ssid);
            strcat(m, " is saved in the modem and is not up yet. Looking again...");
            say(m);
            t_rechk = ser_frames;
            --rechk;
            auto_next = 0;
        } else {
            say("Modem status read.");
            rechk = 0;
            auto_next = boot_auto;      /* (not joined: at the start the program tries by itself, below) */
        }
        break;
    case J_RECONN:
        if (ok && wstate == WP_JOINED) {
            strcpy(m, "Reconnected to ");
            strcat(m, cur_ssid);
            strcat(m, " (");
            strcat(m, cur_ip);
            strcat(m, ").");
            say(m);
        } else {
            say("The saved network did not come up.");
            auto_next = boot_auto;
        }
        break;
    case J_SCAN:
        sort_nets();
        sel = 0;
        utoa(nnet, m, 10);
        strcat(m, ok ? " networks found." : " networks (the scan ended with ERROR).");
        draw_list();
        say(m);
        if (auto_scan) {
            auto_scan = 0;
            auto_pick = 1;
        }
        break;
    case J_JOIN:
        if (ok) {
            wstate = WP_JOINED;
            strcpy(cur_ssid, join_ssid);
            known_add(join_ssid, join_pw);
            strcpy(m, "Joined ");
            strcat(m, join_ssid);
            strcat(m, " ");
            strcat(m, cur_ip);
            strcat(m, ". Saving it in the modem...");
            draw_list();
            auto_save = 1;
        } else {
            strcpy(m, "Could not join ");
            strcat(m, join_ssid);
            strcat(m, " (wrong password, or not in range).");
        }
        say(m);
        break;
    case J_SAVE:
        say(ok ? "Saved in the modem (at 115200 baud): it joins by itself at power-on."
               : "The modem did not save it.");
        break;
    }
    job = J_NONE;
    draw_status();
    if (auto_save) {                    /* a join worked: the modem keeps it for power-on */
        auto_save = 0;
        do_save();
        say("Joined. Saving it in the modem so it joins by itself at power-on...");
        return;
    }
    if (auto_pick) {                    /* the scan was for a known network */
        auto_pick = 0;
        if (auto_known())
            return;
        say(nknown ? "No known network is in range. Select one and press Return."
                   : "No network set. Select one in the list and press Return.");
    }
    if (auto_next) {                    /* not joined after the start: what the program does by itself */
        auto_next = 0;
        if (wstate == WP_FAILED && !tried_conn) {
            tried_conn = 1;
            say("Reconnecting to the saved network...");
            add("ATC");
            add("ATI");
            add("ATI2");
            start_job(J_RECONN);
            return;
        }
        if (nknown && !tried_scan) {
            tried_scan = 1;
            say("Looking for a known network in range...");
            auto_scan = 1;
            do_scan();
            return;
        }
    }
    if (t_rechk)
        return;                         /* (looking again in a moment) */
    boot_auto = 0;
#ifdef WIFI_TEST
    test_step();
#endif
}

static unsigned char ready(void)
{
    if (mst == M_IDLE && job == J_NONE)
        return 1;
    say(uart ? "The modem is busy, or not found." : "There is no serial card.");
    return 0;
}

static void do_scan(void)
{
    if (!ready())
        return;
    nnet = 0;
    draw_list();
    say("Scanning (a few seconds)...");
    add("ATW");
    start_job(J_SCAN);
}

static void do_join(const char *s, const char *p)
{
    if (!ready())
        return;
    if (!wp_ssid_ok(s) || !wp_pw_ok(p)) {
        say("The modem cannot take a name with a comma or a quote, or such a password.");
        return;
    }
    strcpy(join_ssid, s);
    strcpy(join_pw, p);
    strcpy(q[0], "ATW\"");
    strcat(q[0], s);
    strcat(q[0], ",");
    strcat(q[0], p);
    strcat(q[0], "\"");
    qn = 1;
    add("ATI2");
    say("Joining (up to 10 seconds)...");
    start_job(J_JOIN);
}

static void do_save(void)
{
    if (!ready())
        return;
    add("ATB115200");               /* save at 115200, then come back to 57600 */
    add("AT");
    add("AT&W");
    add("ATB57600");                /* back to 57600. Opening this app also ser_syncs to 57600, so a rate set in Dev does not stick. */
    add("AT");
    say("Saving in the modem...");
    start_job(J_SAVE);
}

static void do_reconnect(void)
{
    if (!ready())
        return;
    rechk = 0;
    t_rechk = 0;
    boot_auto = 1;                      /* a failed reconnect goes on to the known networks */
    tried_conn = 1;
    say("Reconnecting to the saved network...");
    add("ATC");
    add("ATI");
    add("ATI2");
    start_job(J_RECONN);
}

static void do_status(void)
{
    boot_auto = 0;
    rechk = 0;
    t_rechk = 0;
    if (!ready())
        return;
    add("ATI");
    add("ATI2");
    start_job(J_STATUS);
}

static void entry_start(unsigned char e)
{
    entry = e;
    elen = 0;
    ebuf[0] = 0;
    draw_msg();
}

static void join_selected(void)
{
    const char *p;
    if (!nnet || !ready())
        return;
    strcpy(join_ssid, nets[sel].ssid);
    p = known_pw(join_ssid);
    if (p)
        do_join(join_ssid, p);
    else if (!nets[sel].lock)
        do_join(join_ssid, "");
    else
        entry_start(E_PW);
}

static void tick(void)
{
    unsigned int n, i;
    unsigned char c;
    if (mst == M_OFF)
        return;
    ser_wake();
    if (mst == M_SYNC && ser_sync_new) {
        ser_sync_new = 0;
        nlen = 0;
    }
    n = ser_get(rx, sizeof rx);
    for (i = 0; i < n; ++i) {
        c = rx[i];
        if (c == 13 || c == 10) {
            line_in();
            nlen = 0;
        } else if (c >= 32 && c < 127 && nlen < sizeof nl - 1)
            nl[nlen++] = c;
    }
    if (t_rechk && mst == M_IDLE && job == J_NONE && ser_frames - t_rechk > RECHK_FRAMES) {
        t_rechk = 0;
        add("ATI");
        add("ATI2");
        start_job(J_STATUS);
        return;
    }
    if (mst == M_SYNC) {
        c = ser_sync_tick(sreply);
        sreply = 0;
        if (c == 1) {
            mst = M_IDLE;
            add("ATE0");
            add("ATI");
            add("ATI2");
            rechk = RECHK_TRIES;
            boot_auto = 1;
            start_job(J_START);
        } else if (c == 2) {
            mst = M_IDLE;
            uart = 0;
            say("The modem does not answer (115200 to 9600 baud).");
            draw_status();
        }
        return;
    }
    if ((mst == M_WAIT || mst == M_BAUD) && ser_frames - t0 > tmax) {
        if (mst == M_BAUD) {
            next_cmd();
            return;
        }
        qn = qi = 0;
        mst = M_IDLE;
        say("The modem did not answer in time.");
        job_done(0);
    }
}

static void modem_start(void)
{
    uart = ser_probe();
    if (!uart)
        return;
    bank = BankAlloc(1);
    if (!bank) {
        uart = 0;
        say("Not enough memory (1 RAM bank).");
        return;
    }
    ser_rxbank = bank;
    intFirstVector = VR_FN(SerIrq);
    asideVector = VR_FN(ser_aside);
    ser_fast = 1;                       /* step 30: 57600, and 115200 while a save is in flight */
    if (ser_open(uart, ser_div(SER_X14, 1152), 0)) {
        uart = 0;
        return;
    }
    mst = M_SYNC;
    ser_sync(SER_X14, 576);
}

static void modem_stop(void)
{
    if (mst != M_OFF) {
        ser_stop();
        intFirstVector = 0;
        asideVector = 0;
        BankFree(bank);
        mst = M_OFF;
    }
}

/*---------------------------------------------------------------- menus */
static void m_about(void), m_quit(void), m_scan(void), m_join(void), m_other(void), m_save(void), m_status(void);
struct item  { const char *text; unsigned char kind; void *p; };
struct menu2 { unsigned char top, bottom; unsigned int left, right; unsigned char flags; struct item i[2]; };
struct menu5 { unsigned char top, bottom; unsigned int left, right; unsigned char flags; struct item i[5]; };
static struct menu2 app_menu = { 14, 14 + 2 * 14, 0, 170, VERTICAL | 2, {
    { "About " APP_NAME "...", MENU_ACTION, m_about },
    { "\x1f" "Quit\tCtrl Q", MENU_ACTION, m_quit } } };
static struct menu5 wifi_menu = { 14, 14 + 5 * 14, 0, 170, VERTICAL | 5, {
    { "Scan\tS", MENU_ACTION, m_scan },
    { "Join the chosen\tReturn", MENU_ACTION, m_join },
    { "Other network...\tH", MENU_ACTION, m_other },
    { "\x1f" "Save in the modem\tW", MENU_ACTION, m_save },
    { "Status\tI", MENU_ACTION, m_status } } };
static const char *const bar_names[2] = { APP_NAME, "Wi-Fi" };
static struct menu2 bar = { 0, 14, 0, 0, HORIZONTAL | UN_CONSTRAINED | 2, {
    { APP_NAME, SUB_MENU, &app_menu },
    { "Wi-Fi", SUB_MENU, &wifi_menu } } };

static void m_about(void)
{
    GotoFirstMenu();
    vr_alert(VA_OK, APP_NAME " 1.0", "Wi-Fi for the card's Zimodem. Robert Coppedge, with the Veranda SDK.");
}
static void m_quit(void)
{
    GotoFirstMenu();
    if (mst != M_OFF && mst != M_SYNC && mst != M_IDLE)
        return;                         /* (a command is out: wait for it) */
    if (mst == M_IDLE) {
        sendstr("ATZ\r");               /* the modem's own saved settings back */
        while (!ser_sent())
            ;
    }
    modem_stop();
    EnterDeskTop();
}
static void m_scan(void)   { GotoFirstMenu(); do_scan(); }
static void m_join(void)   { GotoFirstMenu(); join_selected(); }
static void m_other(void)  { GotoFirstMenu(); if (ready()) entry_start(E_SSID); }
static void m_save(void)   { GotoFirstMenu(); do_save(); }
static void m_status(void) { GotoFirstMenu(); do_status(); }

/*---------------------------------------------------------------- input */
static void press(void)
{
    unsigned int x = mouseXPos, y = mouseYPosW;
    unsigned char i;
    if (mouseData & 0x80)
        return;
    switch (vr_win_hit(&win, x, y)) {
    case VW_XCLOSE:
        m_quit();
        break;
    case VW_BODY:
        for (i = 0; i < nnet; ++i)
            if (y + 11 >= ROWY(i) && y + 11 < ROWY(i) + 14) {
                sel = i;
                draw_list();
            }
        break;
    }
}

static void entry_key(unsigned int k)
{
    if (k == KEY_ESC) {
        entry = E_NONE;
        say("Cancelled.");
        return;
    }
    if (k == KEY_F1) {
        showpw ^= 1;
    } else if (k == KEY_LEFT) {
        if (elen)
            ebuf[--elen] = 0;
    } else if (k == 13) {
        if (entry == E_SSID) {
            if (!wp_ssid_ok(ebuf)) {
                say("Type a name of 1 to 32 characters, without a comma or a quote.");
                return;
            }
            strcpy(join_ssid, ebuf);
            entry_start(E_PW);
            return;
        }
        entry = E_NONE;
        draw_msg();
        do_join(join_ssid, ebuf);
        return;
    } else if (k >= 32 && k < 127 && elen < (entry == E_SSID ? WP_SSID : WP_PW)) {
        ebuf[elen++] = (char)k;
        ebuf[elen] = 0;
    }
    draw_msg();
}

static void key(void)
{
    unsigned int k = keyData;
    if (entry) {
        entry_key(k);
        return;
    }
    if ((keyDataMods & (2 | KEYM_ARROW)) == 2) {
        if ((k & 0x1F) == ('Q' & 0x1F))
            m_quit();
        return;
    }
    switch (k) {
    case KEY_UP:   if (sel) { --sel; draw_list(); } break;
    case KEY_DOWN: if (sel + 1 < nnet) { ++sel; draw_list(); } break;
    case 13:       join_selected(); break;
    case 's': case 'S': do_scan(); break;
    case 'h': case 'H': if (ready()) entry_start(E_SSID); break;
    case 'w': case 'W': do_save(); break;
    case 'i': case 'I': do_status(); break;
    case 'r': case 'R': do_reconnect(); break;
    case 'q': case 'Q': m_quit(); break;
    }
}

/*---------------------------------------------------------------- test build */
#ifdef WIFI_TEST
/* the smoke test's script (tools/wifi/smoke.sh): each step when the one
   before is done; WIFI_STOP=n stops after step n (for a screenshot) */
#ifndef WIFI_STOP
#define WIFI_STOP 99
#endif
static unsigned char tstep;
/* the end of a test run: the emulator stops with its dump (-dump V: the
   screen, for the screenshot), as Veranda's own gates do (jmp $FFFF) */
static void test_end(const char *s)
{
    LogText(s);
    asm("jmp $FFFF");
}
static void test_step(void)
{
    static char m[60];
#ifdef WIFI_BOOT
    /* a start-up run (tools/wifi/smoke.sh boot*): the program joins by itself; report where it ended */
    strcpy(m, wstate == WP_JOINED ? "WIFI BOOT JOINED " : "WIFI BOOT NOT JOINED ");
    strcat(m, cur_ssid);
    strcat(m, " ");
    strcat(m, cur_ip);
    LogText(m);
    test_end("WIFI TEST DONE");
    return;
#endif
    if (tstep >= WIFI_STOP) {
        test_end("WIFI TEST STOPPED");
    }
    switch (tstep++) {
    case 0: LogText("WIFI STEP SCAN"); do_scan(); break;
    case 1:
        strcpy(m, "WIFI SCANNED ");
        utoa(nnet, m + strlen(m), 10);
        LogText(m);
        LogText("WIFI STEP JOIN BAD");
        do_join("Pringles", "wrongpass"); break;
    case 2: LogText(wstate == WP_JOINED ? "WIFI BAD JOINED (WRONG)" : "WIFI BAD REFUSED");
        LogText("WIFI STEP HIDDEN");
        entry_start(E_SSID);
        { const char *s = "Pringles"; while (*s) entry_key(*s++); entry_key(13); }
        { const char *s = "crunchy123"; while (*s) entry_key(*s++); }
        draw_msg();
#if WIFI_STOP == 20
        test_end("WIFI TEST STOPPED");     /* the password box, for a screenshot */
#endif
        entry_key(13); break;
    case 3:
        strcpy(m, wstate == WP_JOINED ? "WIFI JOINED " : "WIFI NOT JOINED ");
        strcat(m, cur_ip);
        LogText(m);
        LogText("WIFI STEP STATUS (the join saved itself)"); do_status();
        tstep = 5;                      /* (no explicit save step any more) */
        break;
    case 5:
        known_load();
        strcpy(m, "WIFI KNOWN ");
        utoa(nknown, m + strlen(m), 10);
        LogText(m);
        LogText("WIFI STEP SCAN2"); do_scan(); break;
    case 6:
        strcpy(m, "WIFI SERIAL LOST ");
        utoa(ser_lost, m + strlen(m), 10);
        strcat(m, " OVERRUNS ");
        utoa(ser_oe, m + strlen(m), 10);
        LogText(m);
        test_end("WIFI TEST DONE");
    }
}
#endif

int main(void)
{
    vr_alert_icon = vr_icon;
    theme_load();
    theme_palette();
    SetPattern(0);
    WRectangle(0, 0, 639, 479);
    theme_rect(0, 80, 2, 58, theme.desk);
    vr_win(&win, APP_NAME);
    left = win.x * 8 + 1;
    right = (win.x + win.w) * 8 - 2;
    top = vr_win_top(&win);
    bottom = vr_win_bottom(&win);
    known_load();
    strcpy(msg, "Looking for the Wi-Fi card...");
    modem_start();
    if (!uart)
        strcpy(msg, "There is no serial card (or the modem's UART does not answer).");
    draw_body();
    theme_menus();
    bar.right = vr_bar_end(bar_names, 2);
    DoMenu((void *)&bar, 0);
    otherPressVec = VR_FN(press);
    keyVector = VR_FN(key);
    appMain = VR_FN(tick);
    LogText("VERANDA WIFI RUNNING");
    return 0;
}
