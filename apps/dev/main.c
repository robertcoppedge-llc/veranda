/* Veranda Dev (phase 3, branch wifi): the laptop pushes a build to the X16
   and starts it there. PUSH only: the X16 listens while this program is
   open (Zimodem's server side: ATA<port>), and never asks the laptop for
   anything unless the opt-in setting "poll" is turned on (off by default;
   not built yet: the setting is kept and shown).

   The protocol (docs/wifi-phase3-notes.md), lines ending in LF, after the
   laptop's connection is taken. One address is kept, never a list. A
   connection from another address is taken too: the right token drops the
   old address and this one is kept; a wrong token is hung up and the
   saved address stays:
     X16:    VDEV1 last=<project> result=<0|1> sub=1 pull=1 del=1 q=1
     laptop: AUTH <token>                    -> OK | ERR (hung up)
             PUT <project> <path> <size> <crc32 hex>
                                             -> GO | ERR <why>; then the bytes in
                                                chunks of 1024, each -> ACK <bytes so far>
                                                (the card write waits in RAM banks until the
                                                next chunk would not fit, then goes out
                                                before that ACK, so the SD write is not
                                                holding bytes that are still arriving);
                                                at the end the file is read back from the card and
                                                its CRC-32 checked, which takes a while for a big
                                                file: WAIT <bytes read so far> every 4 KB meanwhile,
                                                then OK <crc32> | ERR crc.
             SINK <size> <crc32>                -> GO | ERR; the bytes as PUT, ACK every 1024, but
                                                nothing is written and nothing is read back. The
                                                CRC-32 is of the bytes as they arrived. OK <crc32>
                                                | ERR crc. This is the Wi-Fi measurement: the card
                                                is not in the time.
                                                <path> is a file name, or (V2, "sub=1" in the hello)
                                                folders and a name: CAVES/X.BD (at most 3 folders; each
                                                name 1 to 16 of A-Z a-z 0-9 - _ . and not starting
                                                with a dot; no "..", no leading "/", no "\"); the
                                                folders are made under /DEV/<project>/ as needed
             INSTALL <size> <crc32> <path>   -> GO | ERR <why>; the bytes as PUT; the path is
                                                VERANDA/<folders>/<name>.cvt with %20 for each space;
                                                the file is written under a temporary name in its folder,
                                                its CRC-32 is read back from the card, and only then
                                                does it take the name (vr_commit: the old file is
                                                renamed first and stays until the new one has the name)
                                                -> OK <crc32> installed | ERR
             RUN <project> <file>            -> OK run | ERR <why>; then the X16
                                                hangs up and BASIC runs it (Veranda kept)
             RESTART                         -> OK restart; then this program hangs up
                                                and the desktop opens it again (also after
                                                an INSTALL of Veranda Dev itself)
             GET [<project>]                 -> DATA <size> <crc32> + the bytes of
                                                /DEV/<project>/RESULT.TXT | NONE
             LIST <path>                     -> (pull=1 in the hello) D - <name> | F <size> <name> for each entry of a
                                                folder (the rest of the line is the path: any absolute path
                                                on the card, "/" the root), then END | ERR <why>
             FETCH <path>                    -> (pull=1) WAIT <bytes> meanwhile, DATA <size> <crc32> and exactly
                                                <size> bytes | ERR <why> (docs/wifi-list-fetch.md; PUT stays
                                                inside /DEV/<project>/)
             DEL <path>                      -> (del=1 in the hello) OK | ERR <why>: deletes a file
             RMDIR <path>                    -> (del=1) OK | ERR <why>: removes an empty folder. Both: the path
                                                as LIST's: anywhere on the card, but never "/" or /DEV itself (del_ok)
             STAT                            -> OK ip=.. last=.. result=..
             SESS                            -> OK wait=<n>
             SESS LIST                       -> S <slot> <state> <id> <ip|-> <auth> <idle_s> <activity> ... END
             DROP <slot>|SELF                -> OK dropped <slot> | OK bye
             BYE                             -> OK bye, hung up
   Files go to /DEV/<project>/. A PRG must load at $0801 and be 38,657
   bytes at most (Veranda's shell's limit beside the kept Veranda).

   The modem: Zimodem's command mode as Veranda Term's tcp.c drives it on
   the real card (ATE0V1X1Q0&M&D, ATS40=254S45=4, ATF3: one XON, one
   packet "[ id size crc8 ]", ATT<n> to send). The link opens at 115200.
   A damaged packet is asked for again with ATL (the last one the modem
   still holds) before the session is dropped. After a PUT's GO has been
   answered, AT&K0 turns flow control off. On the X16 build that leaves
   the packet flag set, so the body follows packet after packet with no
   XON. ATF3 is sent again before the card is read back. ATF0 is RTS/CTS
   on this firmware and is not sent. MIT, Copyright (c)
   2026 Marcin Spoczynski, rewritten here for one incoming connection).
   Running the program: Veranda's shell's way (shell/prg.c: ToBASIC with
   TOBASIC_KEEP and BASIC's EXEC from bank RB at $BF00, same licence and
   author), and START.REQ brings this program back when Veranda returns.
   Made from the SDK's template/c with tools/newapp.py (same licence).
   Everything else: MIT, Copyright (c) 2026 Robert Coppedge. Written with
   AI assistance. */
#include <string.h>
#include <stdlib.h>
#include <veranda.h>
#include <vr.h>
#include <theme.h>
#include <vrwin.h>
#include <vralert.h>
#include <vrpath.h>
#include <vrser.h>
#include <vrsave.h>

#define APP_NAME "Veranda Dev"
#ifndef RAMBANK
#define RAMBANK (*(volatile unsigned char *)0)
#endif
static unsigned int tb;                 /* the frame of the last packet bytes (a packet coming, a session's last data) */
static unsigned int savblank;           /* the screen saver's delay, kept while a laptop is connected (it is 0 then) */
static unsigned char blanked;
static unsigned char obank;             /* the RAM bank of overlay 1 (app.hdr: overlays = banked) */
static unsigned char qbank;             /* overlay 2: BUSY, SESS LIST, DROP */
#define APP_PATH "/VERANDA/APPS/Internet/Veranda Dev"
#define MAXPRG   38657UL                /* $0801 to $9EFF with the 2-byte address (shell/prg.c) */
#define MAXFILE  0x80000UL              /* any other file: 512 KB */
#define CHUNK    1024
#define XON      0x11
#define CSTK ((unsigned char *)0x8600)      /* (the test build: the C stack's deepest) */
extern const unsigned char vr_icon[128];

/*---------------------------------------------------------------- settings */
static char laptop[16], token[12], last[17];
static unsigned int port = 6464;
static unsigned char poll;
static const char cfgname[] = "DEV.CFG";
static void call_q(void (*fn)(void));
#ifdef DEV_TEST
static void test_session_end(void);
#endif

#pragma code-name (push, "OVERLAY2")
#pragma rodata-name (push, "OVL2RO")
#pragma bss-name (push, "OVL2BSS")

static void cfg_save(void)
{
    static char b[100];
    unsigned char h;
    strcpy(b, "laptop=");
    strcat(b, laptop);
    strcat(b, "\ntoken=");
    strcat(b, token);
    strcat(b, "\nport=");
    utoa(port, b + strlen(b), 10);
    strcat(b, "\npoll=");
    strcat(b, poll ? "1" : "0");
    strcat(b, "\nlast=");
    strcat(b, last);
    strcat(b, "\n");
    vr_cd(VR_DATA);
    h = FOpen((void *)cfgname, 'w');
    if (h >= 2) {
        FWrite(h, b, strlen(b));
        FClose(h);
    }
}

static void new_token(void)
{
    static const char abc[] = "ABCDEFGHJKLMNPQRSTUVWXYZ23456789";
    unsigned char i;
    srand(ser_frames * 251u + *(volatile unsigned char *)0x9F37 + (unsigned int)(*(volatile unsigned char *)0x9F20) * 7u);
    for (i = 0; i < 6; ++i)
        token[i] = abc[rand() & 31];
    token[6] = 0;
}

static void cfg_load(void)
{
    static char b[120];
    unsigned char h, n, i, s;
    char *v;
    vr_cd(VR_DATA);
    h = FOpen((void *)cfgname, 'r');
    n = 0;
    if (h >= 2) {
        n = (unsigned char)FRead(h, b, sizeof b - 1);
        FClose(h);
    }
    b[n] = 0;
    for (i = s = 0; i <= n; ++i)
        if (b[i] == 10 || b[i] == 13 || b[i] == 0) {
            b[i] = 0;
            v = strchr(b + s, '=');
            if (v) {
                *v++ = 0;
                if (!strcmp(b + s, "laptop")) strncpy(laptop, v, sizeof laptop - 1);
                else if (!strcmp(b + s, "token")) strncpy(token, v, sizeof token - 1);
                else if (!strcmp(b + s, "port")) port = atoi(v);
                else if (!strcmp(b + s, "poll")) poll = *v == '1';
                else if (!strcmp(b + s, "last")) strncpy(last, v, sizeof last - 1);
            }
            s = i + 1;
        }
    if (!port)
        port = 6464;
    if (strlen(token) < 4) {
        new_token();
        call_q(cfg_save);
    }
}

#pragma bss-name (pop)
#pragma rodata-name (pop)
#pragma code-name (pop)

/*---------------------------------------------------------------- window */
static struct vrwin win = { 6, 4, 68, 52, 0, 2, VW_CLOSE | VW_FRAME | VW_SHADOW };
static unsigned int left, right, top, bottom;
static char ip[16], msg[80];
#define NLOG 1          /* the resend sits in this bank; one line still shows the listen */
#pragma bss-name (push, "OVL1BSS")
static char logl[NLOG][64];     /* the window's log: the overlay stays mapped (LoadOverlay), and main RAM is full */
static unsigned long link_bps, link_bytes;
static unsigned int link_b100, link_t0, link_oe, link_fail;
static unsigned char link_arm, sweep_pending, step_pending, slow_pending;
#pragma bss-name (pop)
static char link_l[56];        /* "921600 baud, in N B/s  overruns N" */
static unsigned char nlog;
enum { E_NONE, E_LAPTOP };
static unsigned char entry;
static char ebuf[16];
static unsigned char elen;
static char lineb[90];             /* a line the kernel draws, and the copy of an overlay string */

static void text(const char *s, unsigned int x, unsigned int y)
{
    if ((unsigned int)s >= 0xA000) {    /* the font reader maps its own bank */
        strncpy(lineb, s, sizeof lineb - 1);
        lineb[sizeof lineb - 1] = 0;
        s = lineb;
    }
    WPutString((void *)s, x, y);
}

/* menu and the first draw run with the kernel's bank in. The link line
   and the speed change live in overlay 1. */
static void link_line(void);
static void link_init(void);
static void link_note(void);
static void speed_step(void);
static void speed_sweep(void);
static void call_ovl(void (*fn)(void))
{
    unsigned char b = RAMBANK;
    RAMBANK = obank;
    fn();
    RAMBANK = b;
}

static void call_q(void (*fn)(void))
{
    unsigned char b = RAMBANK;
    RAMBANK = qbank;
    fn();
    RAMBANK = b;
}

static void clear(unsigned int y0, unsigned int y1)
{
    SetPattern(0);
    WRectangle(left + 1, y0, right - 1, y1);
}

static void draw_head(void)
{
    UseFont(FONT_UI);
    clear(top + 4, top + 74);
    currentMode = SET_BOLD;
    call_ovl(link_line);                /* the rate, and the bytes that arrived */
    currentMode = 0;
    strcpy(lineb, "Listening on ");
    strcat(lineb, ip[0] ? ip : "(address not known yet)");
    strcat(lineb, " port ");
    utoa(port, lineb + strlen(lineb), 10);
    text(lineb, left + 12, top + 32);
    strcpy(lineb, "Laptop: ");
    strcat(lineb, laptop[0] ? laptop : "any home address, the first to give the token is paired");
    text(lineb, left + 12, top + 46);
    strcpy(lineb, "Token: ");
    strcat(lineb, token);
    strcat(lineb, "      Push only. Polling the laptop: ");
    strcat(lineb, poll ? "on (not built yet)" : "off");
    text(lineb, left + 12, top + 60);
    UseSystemFont();
}

static void draw_log(void)
{
    unsigned char i, b;
    UseFont(FONT_UI);
    clear(top + 78, bottom - 48);
    b = RAMBANK;
    for (i = 0; i < nlog; ++i) {
        RAMBANK = obank;
        strncpy(lineb, logl[i], sizeof lineb - 1);
        lineb[sizeof lineb - 1] = 0;
        RAMBANK = b;
        WPutString(lineb, left + 12, top + 92 + i * 14);
    }
    UseSystemFont();
}

static void draw_msg(void)
{
    static char l[60];
    UseFont(FONT_UI);
    clear(bottom - 44, bottom - 2);
    if (entry) {
        strcpy(l, "Laptop's address (empty: pair with the next): ");
        strcat(l, ebuf);
        strcat(l, "_");
        currentMode = SET_BOLD;
        text(l, left + 12, bottom - 30);
        currentMode = 0;
        text("Return keeps it, Esc cancels", left + 12, bottom - 16);
    } else {
        text(msg, left + 12, bottom - 30);
        text("L address   T token   P poll   B speed   Q quit", left + 12, bottom - 16);
    }
    UseSystemFont();
}

static void event(const char *s)
{
    unsigned char b = RAMBANK;
    RAMBANK = obank;                    /* logl is in the overlay's bank */
    if (nlog == NLOG) {
        memmove(logl[0], logl[1], sizeof logl[0] * (NLOG - 1));
        --nlog;
    }
    strncpy(logl[nlog], s, sizeof logl[0] - 1);
    logl[nlog][sizeof logl[0] - 1] = 0;
    ++nlog;
    RAMBANK = b;
    draw_log();
#ifdef DEV_TEST
    {
        static char t[80];
        strcpy(t, "VDEV ");
        strncat(t, s, 70);
        LogText(t);
    }
#endif
}

static void say(const char *s)
{
    strncpy(msg, s, sizeof msg - 1);
    draw_msg();
}

/*---------------------------------------------------------------- CRCs */
static unsigned long crc32t[16];          /* a nibble at a time: 64 bytes, not 1 KB */
#pragma bss-name (push, "OVL1BSS")           /* tick() and call_ovl have this bank in; main RAM stops at $85FF */
static unsigned char crc8t[256];
#pragma bss-name (pop)
static void crc_init(void)
{
    unsigned int i;
    unsigned char k, c;
    unsigned long v;
    for (i = 0; i < 16; ++i) {
        v = i;
        for (k = 4; k; --k)
            v = (v & 1) ? (v >> 1) ^ 0xEDB88320UL : v >> 1;
        crc32t[i] = v;
    }
    for (i = 0; i < 256; ++i) {
        c = (unsigned char)i;
        for (k = 8; k; --k)
            c = (c & 1) ? (c >> 1) ^ 0x8C : c >> 1;
        crc8t[i] = c;
    }
}
static unsigned long crc32_add(unsigned long c, const unsigned char *p, unsigned int n)
{
    while (n--)
    {
        c ^= *p++;
        c = crc32t[(unsigned char)c & 15] ^ (c >> 4);
        c = crc32t[(unsigned char)c & 15] ^ (c >> 4);
    }
    return c;
}
static void hex32(unsigned long v, char *o)
{
    static const char hx[] = "0123456789abcdef";
    signed char i;
    for (i = 7; i >= 0; --i) {
        o[i] = hx[(unsigned char)v & 15];
        v >>= 4;
    }
    o[8] = 0;
}

/*---------------------------------------------------------------- the modem */
enum { M_OFF, M_SYNC, M_RUN, M_GONE };
enum { OP_NONE, OP_CMD, OP_SEND, OP_PULL };
static unsigned char mst, bank, uart, op, sreply;
static char q[6][28];          /* AT commands are short; six cover the listen setup */
static unsigned char qn, qi;
static unsigned int t0;
static unsigned char rx[64];
static char nl[64];
static unsigned char nlen;
static unsigned char pst, pcrc;         /* a packet's payload coming */
static unsigned int pid, pwant, plen;
static unsigned char rtry, qpull;       /* ATL tries for this packet; the next command is a pull, not an OK */
static unsigned char stage[256];
static unsigned int cid, pend_cid;      /* the session's channel; the one being checked */
static char peer[16];
static unsigned char inst;
static unsigned char session, authed, hang_after, run_after, result_sent, relaunch, pulled; /* pulled: XONs sent, header not in yet */
static unsigned char stream;            /* 0 off; 1 GO answered, send AT&K0; 2 that command is out; 3 packets, no XON */
static unsigned char sink;              /* 1: the bytes are CRC'd and not written */
static unsigned long sinkcrc;
static unsigned int wait_id[2];        /* connections the modem is holding until this session ends */
static unsigned char nwait;
static unsigned char wait_busy[2];     /* 1: this queued id still needs BUSY <pos> <n> */
static unsigned int refuse_id;         /* a 4th+ connection waiting for BUSY 0 2 then ATH */
static unsigned int refuse_id2;        /* a further extra, hung up after the first refuse */
static unsigned char refuse_busy;
static unsigned char busy_op;          /* 0 idle; 1 ATC out; 2 ATT out; 3 ATC back or ATH */
static unsigned char busy_slot;        /* 0-1 queued, 0xFF refused */
static unsigned int busy_id;
static char busy_line[12];
static unsigned long shot_left;         /* bytes of VRAM still to send (0: none) */
static unsigned char fh;                /* the file being received */
static unsigned char vh, gh, lst;       /* the file read back from the card (verifying); FETCH: the file being read; LIST: a listing is open */
static unsigned char txbuf[272];           /* a 256-byte read still fits; the resend kept the queue short */
static unsigned int txh, txt, sendn;

static void sendstr(const char *s)
{
    while (*s)
        ser_byte(*s++);
}

static void add(const char *s)
{
    if (qn < 6)
        strcpy(q[qn++], s);
}

static void add_num(const char *s, unsigned int n)
{
    static char b[24];
    strcpy(b, s);
    utoa(n, b + strlen(b), 10);
    add(b);
}

static void out(const char *s)          /* a protocol line to the laptop */
{
    unsigned int n = strlen(s);
    if (txh + n + 1 <= sizeof txbuf) {
        memcpy(txbuf + txh, s, n);
        txh += n;
        txbuf[txh++] = 10;
    }
}

static void session_start(void);
static void session_end(void);
static void do_run(void);
static void leave_new(void);
static void modem_stop(unsigned char reset);

static void busy_att(void);
static void busy_step(void);
static void c_sess_list(void);
static void c_drop(char *p);

static void cmd_done(unsigned char ok)
{
    const char *c = q[qi - 1];
    op = OP_NONE;
    if (busy_op == 1 && c[2] == 'C' && c[3] != '0') {
        if (ok) {
            unsigned char qb = RAMBANK;
            RAMBANK = qbank;
            busy_att();
            RAMBANK = qb;
        }
        else {
            if (busy_slot == 0xFF)
                refuse_busy = 1;        /* try the hangup later; keep the id */
            else if (busy_slot < 2)
                wait_busy[busy_slot] = 1;
            busy_op = 0;
        }
        if (qi == qn)
            qn = qi = 0;
        return;
    }
    if (busy_op == 3) {
        busy_op = 0;
        if (qi == qn)
            qn = qi = 0;
        return;
    }
    if (c[2] == 'C' && c[3] == '0' && !c[4]) {       /* ATC0 answered: the peer is known */
        if (ok)
            session_start();
    }
    if (c[2] == '&' && c[3] == 'K') {
        if (ok && stream == 2)
            stream = 3;                 /* packets now follow with no XON */
        else if (stream == 2)
            stream = 0;                 /* AT&K0 failed: ATF3 is still on, so an XON still pulls one packet */
    }
    if (c[2] == 'H' && run_after && qi == qn) {
        qn = qi = 0;
        do_run();
    }
    if (qi == qn)
        qn = qi = 0;
}

static unsigned int lnum(const char *s)
{
    unsigned int v = 0;
    while (*s == ' ')
        ++s;
    while (*s >= '0' && *s <= '9')
        v = v * 10 + (*s++ - '0');
    return v;
}

static void proto_byte(unsigned char c);
static void put_bytes(void);
static void pull_ahead(void);

static void header(void)
{
    unsigned int v[4];
    unsigned char n = 0, i = 1;
    while (n < 4) {
        while (nl[i] == ' ')
            ++i;
        if (nl[i] < '0' || nl[i] > '9')
            break;
        v[n] = 0;
        while (nl[i] >= '0' && nl[i] <= '9')
            v[n] = v[n] * 10 + (nl[i++] - '0');
        ++n;
    }
    if (op == OP_PULL)
        op = OP_NONE;
    if (n < 3)
        return;
    pid = v[0];
    pwant = v[1];
    pcrc = (unsigned char)v[2];
    plen = 0;
    if (pulled)
        --pulled;                       /* this header uses one XON from the burst */
    if (pwant && pwant <= 256) {
        pst = 1;
        tb = ser_frames;
        pull_ahead();
    }
}

static void pkt_bad(void);
static unsigned char pkt_short(void);

static void packet(void)
{
    unsigned char c = 0;
    unsigned int i;
    pst = 0;
    for (i = 0; i < plen; ++i)
        c = crc8t[c ^ stage[i]];
    if (c != pcrc) {
        pkt_bad();
        return;
    }
    rtry = 0;
    if (!session || pid != cid)
        return;
    put_bytes();
}

static void line_in(void)
{
    char *p;
    nl[nlen] = 0;
    if (!nlen)
        return;
    if (mst == M_SYNC) {
        if (!strcmp(nl, "OK")) sreply = 1;
        else if (!strcmp(nl, "ERROR")) sreply = 2;
        return;
    }
    if (nl[0] == '[') {
        header();
        return;
    }
    if (!strcmp(nl, "OK") || !strcmp(nl, "ERROR")) {
        if (op == OP_SEND && busy_op == 2) {
            op = OP_NONE;
            if (busy_slot == 0xFF) {
                add_num("ATH", busy_id);    /* BUSY sent or failed: still hang up */
                refuse_id = refuse_id2;
                refuse_id2 = 0;
                refuse_busy = refuse_id != 0;
                if (session)
                    add_num("ATC", cid);
            } else if (session)
                add_num("ATC", cid);
            busy_op = 3;
        } else if (op == OP_SEND) {
            op = OP_NONE;
            txt += sendn;
            if (txt == txh)
                txt = txh = 0;
        } else if (op == OP_CMD)
            cmd_done(nl[0] == 'O');
        return;
    }
    if (!memcmp(nl, "CONNECTED ", 10)) {
        if (lnum(nl + 10) == pend_cid) {
            p = strchr(nl + 10, ' ');
            if (p) {
                strncpy(peer, p + 1, sizeof peer - 1);
                p = strchr(peer, ':');
                if (p)
                    *p = 0;
            }
        }
        return;
    }
    if (!memcmp(nl, "CONNECT", 7)) {
        if (!session && !pend_cid) {
            pend_cid = lnum(nl + 7);
            peer[0] = 0;
            add_num("ATC", pend_cid);
            add("ATC0");
        } else if (nwait < 2) {
            wait_id[nwait] = lnum(nl + 7);   /* the modem keeps it; this session finishes first (no log: drawing here drops UART bytes) */
            wait_busy[nwait] = 1;
            ++nwait;
        } else if (!refuse_id) {
            refuse_id = lnum(nl + 7);       /* BUSY 0 2, then ATH, at the next safe point */
            refuse_busy = 1;
        } else if (!refuse_id2) {
            refuse_id2 = lnum(nl + 7);      /* another extra: hang up after the first refuse */
        }
        return;
    }
    if (!memcmp(nl, "NO CARRIER", 10)) {
        unsigned int nid = lnum(nl + 10);
        unsigned char wi, wj;
        if (session && (nid == cid || !nid))
            session_end();
        for (wi = 0; wi < nwait; ++wi)
            if (wait_id[wi] == nid) {
                for (wj = wi; wj + 1 < nwait; ++wj) {
                    wait_id[wj] = wait_id[wj + 1];
                    wait_busy[wj] = wait_busy[wj + 1];
                }
                --nwait;
                break;
            }
        if (refuse_id && refuse_id == nid) {
            refuse_id = refuse_id2;
            refuse_id2 = 0;
            refuse_busy = refuse_id != 0;
        } else if (refuse_id2 && refuse_id2 == nid) {
            refuse_id2 = 0;
        }
        if (op == OP_PULL)
            op = OP_NONE;
        return;
    }
    if (nl[0] >= '0' && nl[0] <= '9' && strchr(nl, '.') && qi && q[qi - 1][2] == 'I')
        strncpy(ip, nl, sizeof ip - 1);
}

static void step(void)
{
    const char *c;
    unsigned int n;
    if (op != OP_NONE) {
        if (ser_frames - t0 > (op == OP_PULL ? 30 : 240)) {
            if (op == OP_CMD) {
                event("The modem did not answer a command.");
                cmd_done(0);
            }
            op = OP_NONE;
            pst = 0;
        }
        return;
    }
    if (pst) {                          /* a packet's bytes stopped short (lost on the way): nothing would ever end it, and no */
        if ((unsigned int)(ser_frames - tb) > ((fh || sink) ? 30 : 120)) { /* a transfer asks ATL before giving up */
            pst = 0;
            if ((fh || sink) && pkt_short())
                return;
            if (session) {
                hang_after = 1;
                if (link_b100 > 576)    /* one rung slower, once this session has hung up */
                    slow_pending = 1;
            }
            strcpy(msg, "A packet came short (lost ");
            utoa(ser_lost, msg + strlen(msg), 10);
            strcat(msg, ", overruns ");
            utoa(ser_oe, msg + strlen(msg), 10);
            strcat(msg, "): session dropped.");
            event(msg);
        }
        return;
    }
    if (session && !hang_after && !vh && !gh && !lst && !shot_left && (unsigned int)(ser_frames - tb) > 5400) {
        hang_after = 1;                 /* (a stuck client must not lock the others out) */
        event("Idle for 90 seconds: the session is dropped.");
    }
    if (!session && !pend_cid && nwait && qi == qn && busy_op == 0) {
        pend_cid = wait_id[0];
        wait_id[0] = wait_id[1];
        wait_busy[0] = wait_busy[1];
        --nwait;
        wait_busy[nwait] = 0;
        peer[0] = 0;
        add_num("ATC", pend_cid);
        add("ATC0");
        event("Taking the next connection.");
    }
    if (relaunch && txt == txh && qi == qn) {   /* the answer has gone out: the desktop opens this program again */
        relaunch = 0;
        leave_new();
    }
    if (qi < qn) {
        c = q[qi++];
        sendstr(c);
        ser_byte(13);
        op = qpull ? OP_PULL : OP_CMD;  /* ATL answers with the packet, not OK */
        qpull = 0;
        t0 = ser_frames;
        return;
    }
    if (session && txt < txh) {
        n = txh - txt;
        if (n > 250)
            n = 250;
        sendn = n;
        sendstr("ATT");
        {
            static char b[6];
            utoa(n, b, 10);
            sendstr(b);
        }
        ser_byte(13);
        for (; n; --n)
            ser_byte(txbuf[txt + sendn - n]);
        op = OP_SEND;
        t0 = ser_frames;
        return;
    }
    if (session && hang_after && txt == txh) {
        hang_after = 0;
        add_num("ATH", cid);
        session_end();
        return;
    }
    if (busy_op == 0 && !pst && stream == 0 && op == OP_NONE && qi == qn && txt == txh &&
        !fh && !sink && !vh && !gh && !lst && !shot_left && (session || refuse_busy || refuse_id2)) {
        {
            unsigned char qb = RAMBANK;
            RAMBANK = qbank;
            busy_step();
            RAMBANK = qb;
        }
        if (busy_op)
            return;
    }
    if (stream == 1 && op == OP_NONE && txt == txh && qi == qn) {
        add("AT&K0");                   /* flow off; the X16 build leaves the packet flag set, so packets follow */
        stream = 2;
    }
    if (stream == 3 && !fh && vh && op == OP_NONE && txt == txh && qi == qn) {
        add("ATF3");                    /* one XON, one packet, before the card read-back */
        stream = 0;
        return;
    }
    if (stream)
        return;                         /* no XON until ATF3 is back */
    if (busy_op)
        return;                         /* switching connections for BUSY */
    if (pulled)
        return;                         /* a burst of XONs is already waiting on headers */
    if (session || ser_frames - t0 > 30) {      /* (listening: an XON now and then lets the modem speak) */
        ser_byte(XON);
        op = OP_PULL;
        t0 = ser_frames;
    }
}

/*---------------------------------------------------------------- the protocol */
static char pl[100];
static unsigned char pll, ptrunc;
static unsigned long fsize, fgot, fcrc, fwant;
static unsigned int chunk;
static unsigned char hold_bank, hold_nb; /* consecutive RAM banks for one PUT; 0: write each packet */
static unsigned int hold_at;             /* bytes sitting in those banks, not on the card yet */

/* Up to four packets in flight (this one plus three XONs, about 1 KB). Only bytes
   the laptop has already sent in this 1024-byte chunk, so an XON is not still
   outstanding when the ACK goes out and the card is written. */
static void pull_ahead(void)
{
    unsigned int cap, at, spare;
    unsigned long left;
    if (stream)
        return;                         /* AT&K0: an XON would be typed into the modem's command line */
    if (!session || !fh || !fwant || !hold_nb || hang_after || vh || gh || lst || shot_left)
        return;
    if (qi != qn || txt != txh)
        return;
    if ((unsigned int)chunk + pwant >= CHUNK || fgot + pwant >= fwant)
        return;
    cap = (unsigned int)hold_nb << 13;
    if (hold_at + (CHUNK - chunk) + CHUNK > cap)
        return;
    at = (unsigned int)chunk + pwant + (unsigned int)pulled * 254u;
    if (at >= CHUNK)
        return;
    spare = CHUNK - at;
    left = fwant - fgot - pwant;
    if ((unsigned long)pulled * 254u >= left)
        return;
    left -= (unsigned long)pulled * 254u;
    if (left < spare)
        spare = (unsigned int)left;
    while (pulled < 3 && spare) {       /* this packet + 3 XONs = 4 packets */
        ser_byte(XON);
        ++pulled;
        t0 = ser_frames;
        if (spare > 254)
            spare -= 254;
        else
            break;
    }
}
static char proj[17], fname[17];
/* (vh, the file read back from the card (verifying), 0 none: with the modem's variables above) */
static unsigned long vc, vgot, vnext;   /* its running CRC-32, bytes read, next WAIT */
static char fpath[48], *fleaf;          /* PUT's path cut into its names (each ends in 0); the file's name */
#pragma bss-name (push, "OVL1BSS")           /* (what only the overlay uses: in its bank, not in main RAM) */
static unsigned char lhead;             /* (gh, FETCH: the file being read; lst: LIST: a listing is open (lhead: its header is next) */
static unsigned long gleft, gcrc, gsize, gnext;     /* FETCH: bytes still to read, the running CRC-32, the size, the next WAIT */
static unsigned char gpass;             /* FETCH: 1 the CRC-32 pass, 2 the bytes going out */
#pragma bss-name (pop)
#define dent stage                      /* (LIST: DirNext's line: the laptop sends nothing meanwhile) */

static unsigned char okname(const char *s)
{
    unsigned char n = 0;
    if (!*s || *s == '.')
        return 0;
    for (; *s; ++s, ++n)
        if (n == 16 || !((*s >= 'A' && *s <= 'Z') || (*s >= 'a' && *s <= 'z') || (*s >= '0' && *s <= '9') || *s == '_' || *s == '-' || *s == '.'))
            return 0;
    return 1;
}

static unsigned char is_prg(const char *s)
{
    const char *e = strrchr(s, '.');
    return e && (e[1] | 32) == 'p' && (e[2] | 32) == 'r' && (e[3] | 32) == 'g' && !e[4];
}

static unsigned char cd_proj(const char *p, unsigned char make)
{
    static char path[24];
    if (ChDir("/DEV")) {
        if (!make || (ChDir("/"), MkDir("DEV")) || ChDir("/DEV"))
            return 1;
    }
    strcpy(path, "/DEV/");
    strcat(path, p);
    if (ChDir(path)) {
        if (!make || MkDir((void *)p) || ChDir(path))
            return 1;
    }
    return 0;
}

static unsigned char cd_seg(const char *p, unsigned char make)
{
    if (ChDir((void *)p) && (!make || MkDir((void *)p) || ChDir((void *)p)))
        return 1;
    return 0;
}

/* PUT's path: 1 to 4 names (CAVES/X.BD), each okname's; fpath holds them cut, fleaf the last (the file).
   Nothing absolute or upward: the first name cannot be empty, a name cannot be ".." or start with a dot,
   and "/" is the only separator ("\" and ":" are not name letters). 1: refused */
static unsigned char rel_path(const char *s)
{
    char *p, *e;
    unsigned char depth = 0;
    if (strlen(s) > sizeof fpath - 1)
        return 1;
    strcpy(fpath, s);
    for (p = fpath;; p = e + 1) {
        e = strchr(p, '/');
        if (e)
            *e = 0;
        if (!okname(p) || ++depth > 4)
            return 1;
        if (!e) {
            fleaf = p;
            return 0;
        }
    }
}

static unsigned char cd_dirs(unsigned char make)    /* from /DEV/<project>: the path's folders */
{
    char *p;
    for (p = fpath; p != fleaf; p += strlen(p) + 1)
        if (cd_seg(p, make))
            return 1;
    return 0;
}

static unsigned char result_there(const char *p)
{
    unsigned char h;
    if (!p[0] || cd_proj(p, 0))
        return 0;
    h = FOpen("RESULT.TXT", 'r');
    if (h < 2)
        return 0;
    FClose(h);
    return 1;
}

#pragma code-name (push, "OVERLAY2")
#pragma rodata-name (push, "OVL2RO")
#pragma bss-name (push, "OVL2BSS")

static void busy_step(void)
{
    unsigned char bi;
    if ((refuse_busy && refuse_id) || refuse_id2) {
        if (!refuse_id) {
            refuse_id = refuse_id2;
            refuse_id2 = 0;
        }
        busy_slot = 0xFF;
        busy_id = refuse_id;
        strcpy(busy_line, "BUSY 0 2\n");
        refuse_busy = 0;
        add_num("ATC", busy_id);
        busy_op = 1;
        return;
    }
    if (!session)
        return;
    for (bi = 0; bi < nwait; ++bi)
        if (wait_busy[bi]) {
            busy_slot = bi;
            busy_id = wait_id[bi];
            strcpy(busy_line, "BUSY 0 0\n");
            busy_line[5] = (char)('1' + bi);
            busy_line[7] = (char)('0' + nwait);
            wait_busy[bi] = 0;
            add_num("ATC", busy_id);
            busy_op = 1;
            return;
        }
}

static void busy_att(void)
{
    unsigned char n = (unsigned char)strlen(busy_line);
    sendstr("ATT");
    {
        static char b[4];
        utoa(n, b, 10);
        sendstr(b);
    }
    ser_byte(13);
    sendstr(busy_line);
    op = OP_SEND;
    busy_op = 2;
    t0 = ser_frames;
}

#pragma bss-name (pop)
#pragma rodata-name (pop)
#pragma code-name (pop)

static void hello(void)
{
    static char b[64];
    strcpy(b, "VDEV1 last=");
    strcat(b, last[0] ? last : "-");
    strcat(b, " result=");
    strcat(b, result_there(last) ? "1" : "0");
    strcat(b, " sub=1 pull=1 del=1 q=1");     /* (subfolders; LIST/FETCH; DEL/RMDIR; the waiting queue) */
    out(b);
}

static void blank_back(void)
{
    if (blanked) {
        blankDelay = savblank;
        blanked = 0;
    }
}

static void session_start(void)
{
    tb = ser_frames;
    pst = 0;
    if (!blanked) {                     /* (no screen saver or blanking while the laptop is connected) */
        savblank = blankDelay;
        blankDelay = 0;
        blanked = 1;
    }
    session = 1;
    stream = 0;
    sink = 0;
    rtry = 0;
    authed = 0;
    cid = pend_cid;
    pend_cid = 0;
    pll = ptrunc = 0;
    fh = 0;
    hold_at = 0;
    pulled = 0;
    txh = txt = 0;
    strcpy(msg, "The laptop connected from ");
    strcat(msg, peer);
    event(msg);
    hello();
}

static void session_end(void)
{
    if (fh || vh) {
        FClose(fh ? fh : vh);
        fh = vh = 0;
        FDelete(fname);
    }
    if (gh) {
        FClose(gh);
        gh = 0;
    }
    if (lst) {                          /* (a listing is read to its end: none stays open) */
        while (!DirNext(dent))
            ;
        lst = 0;
    }
    if (stream >= 2)
        add("ATF3");                    /* a dropped session must not leave the modem with flow control off */
    stream = 0;
    sink = 0;
    session = 0;
    hold_at = 0;
    pulled = 0;
    busy_op = 0;
    inst = 0;
    blank_back();
    event("The connection ended.");
#ifdef DEV_TEST
    call_q(test_session_end);
#endif
}

#ifdef DEV_TEST
#pragma code-name (push, "OVERLAY2")
static void test_session_end(void)
{
    static char t[24];
    unsigned int d;
    for (d = 0; CSTK[d] == 0xA5; ++d)
        ;
    strcpy(t, "VDEV CSTACK ");
    utoa(0x1C0 - d, t + 12, 10);
    LogText(t);
    if (result_sent) {
        LogText("VDEV TEST DONE");
        asm("jmp $FFFF");
    }
}
#pragma code-name (pop)
#endif

static char *word(char **p)
{
    char *s = *p, *e;
    while (*s == ' ')
        ++s;
    e = s;
    while (*e && *e != ' ')
        ++e;
    if (*e)
        *e++ = 0;
    *p = e;
    return s;
}

static unsigned long hexval(const char *s)
{
    unsigned long v = 0;
    for (; *s; ++s)
        v = (v << 4) | (*s <= '9' ? *s - '0' : (*s | 32) - 'a' + 10);
    return v;
}

static void err(const char *s)
{
    static char b[110];
    strcpy(b, "ERR ");
    strcat(b, s);
    out(b);
    event(b);
}

#pragma code-name (push, "OVERLAY2")
#pragma rodata-name (push, "OVL2RO")
static void c_put(char *p)
{
    char *a = word(&p), *b = word(&p), *s = word(&p), *c = word(&p);
    static char m[80];
    if (!okname(a) || !*s || strlen(c) != 8 || rel_path(b)) {
        err("PUT <project> <path> <size> <crc32>: names of 1-16 of A-Z a-z 0-9 - _ . ; up to 3 folders (A/B/F.X)");
        return;
    }
    fwant = atol(s);
    if (is_prg(fleaf) && fleaf == fpath && fwant > MAXPRG) {
        err("too big: 38657 bytes at most beside Veranda; a loader PRG under that can load the rest");
        return;
    }
    if (fwant > MAXFILE) {
        err("too big: 512 KB at most for a file");
        return;
    }
    if (cd_proj(a, 1)) {
        err("/DEV/<project> could not be made");
        return;
    }
    if (cd_dirs(1)) {
        err("a folder under /DEV/<project> could not be made");
        return;
    }
    strcpy(proj, a);
    strcpy(fname, fleaf);
    fh = FOpen(fname, 'w');
    if (fh < 2) {
        fh = 0;
        err("the file could not be written");
        return;
    }
    fcrc = hexval(c);
    fgot = 0;
    chunk = 0;
    hold_at = 0;
    fsize = 0xFFFFFFFFUL;
    strcpy(m, "Receiving /DEV/");
    strcat(m, a);
    strcat(m, "/");
    strncat(m, b, 40);
    event(m);
    out("GO");
    if (fwant)
        stream = 1;                     /* AT&K0 once this GO has been answered; then packets, with no XON */
    else
        proto_byte(0);                  /* (an empty file: done at once) */
}
#pragma rodata-name (pop)
#pragma code-name (pop)

static char sroot[] = "/";          /* (a name for the DOS stays in main RAM, not in an overlay's bank) */

#pragma code-name (push, "OVERLAY1")
#pragma rodata-name (push, "OVL1RO")        /* (its strings too: main RAM has no room) */

/* Wi-Fi only: same packets and ACKs as PUT. ATF3 is queued before OK, so flow is back before the answer.
   tick() has this bank in, which is when a packet and a command line both run. */
static void sink_done(void)
{
#pragma bss-name (push, "OVL1BSS")
    static char b[16];
#pragma bss-name (pop)
    unsigned long c = sinkcrc ^ 0xFFFFFFFFUL;
    sink = 0;
    if (stream >= 2) {
        add("ATF3");
        stream = 0;
    }
    if (c != fcrc) {
        err("crc");
        return;
    }
    strcpy(b, "OK ");
    hex32(c, b + 3);
    out(b);
}

static void c_sink(char *p)
{
    char *s = word(&p), *c = word(&p);
    if (fh || vh || sink) {
        err("busy");
        return;
    }
    if (!*s || strlen(c) != 8) {
        err("SINK");
        return;
    }
    fwant = atol(s);
    if (fwant > MAXFILE) {
        err("size");
        return;
    }
    fcrc = hexval(c);
    fgot = 0;
    chunk = 0;
    sinkcrc = 0xFFFFFFFFUL;
    sink = 1;
    out("GO");
    if (fwant)
        stream = 1;                     /* same packet flow as PUT; the card is the only difference */
    else
        sink_done();
}

/* INSTALL: the path of a .cvt under VERANDA/ ("%20" is a space). inst: 1 while one is coming */
static char idir[56], iname[34];

static unsigned char inst_path(char *p)
{
    static char t[90];
    unsigned char n = 0, i, seg = 0, depth = 0;
    char *s;
    for (s = p; *s && n < sizeof t - 1; ++s) {
        if (s[0] == '%' && s[1] == '2' && s[2] == '0') {
            t[n++] = ' ';
            s += 2;
        } else
            t[n++] = *s;
    }
    t[n] = 0;
    if (*s || n < 14 || memcmp(t, "VERANDA/", 8) || t[8] == '.' || t[8] == '/')
        return 1;
    for (i = 0; i < n; ++i) {
        if (t[i] == '/') {
            if (!seg || ++depth > 4)
                return 1;
            seg = 0;
        } else {
            if (t[i] < ' ' || t[i] > 'z' || t[i] == '\\' || t[i] == ':' || t[i] == '*' || t[i] == '?' || t[i] == '"' || t[i] == '=' || t[i] == ',' || t[i] == '@' || t[i] == '$')
                return 1;
            if (t[i] == '.' && (!seg || t[i - 1] == '.' || (t[i + 1] == '.')))
                return 1;           /* no "..", no segment starting with a dot (.SYSTEM) */
            if (++seg > 30)
                return 1;
        }
    }
    s = strrchr(t, '/');
    if (!s || !s[1] || strlen(s + 1) > sizeof iname - 1)
        return 1;
    n = (unsigned char)strlen(s + 1);
    if (n < 5 || t[strlen(t) - 4] != '.' || (t[strlen(t) - 3] | 32) != 'c' || (t[strlen(t) - 2] | 32) != 'v' || (t[strlen(t) - 1] | 32) != 't')
        return 1;                   /* only .cvt files */
    strcpy(iname, s + 1);
    *s = 0;
    idir[0] = '/';
    strncpy(idir + 1, t, sizeof idir - 2);
    idir[sizeof idir - 1] = 0;
    return 0;
}

static unsigned char cd_inst(void)
{
    static char one[34];
    char *a = idir + 1, *e;
    if (ChDir(sroot))
        return 1;
    for (;;) {
        e = strchr(a, '/');
        if (e)
            *e = 0;
        strcpy(one, a);
        if (ChDir(one) && (MkDir(one) || ChDir(one))) {
            if (e)
                *e = '/';
            return 1;
        }
        if (!e)
            return 0;
        *e = '/';
        a = e + 1;
    }
}

static void c_install(char *p)
{
    char *s = word(&p), *c = word(&p), *path = word(&p);
    static char m[80];
    if (!*s || strlen(c) != 8 || inst_path(path)) {
        err("INSTALL <size> <crc32> VERANDA/<folders>/<name>.cvt (%20 for a space; .cvt only, not .SYSTEM)");
        return;
    }
    fwant = atol(s);
    if (fwant < 16 || fwant > MAXFILE) {
        err("size: 16 bytes to 512 KB");
        return;
    }
    if (cd_inst()) {
        err("the folder could not be made");
        return;
    }
    strcpy(fname, "~DEVIN.TMP");
    fh = FOpen(fname, 'w');
    if (fh < 2) {
        fh = 0;
        err("the file could not be written");
        return;
    }
    inst = 1;
    fcrc = hexval(c);
    fgot = 0;
    chunk = 0;
    hold_at = 0;
    fsize = 0xFFFFFFFFUL;
    strcpy(m, "Installing ");
    strncat(m, idir + 1, 30);
    strcat(m, "/");
    strncat(m, iname, 30);
    event(m);
    out("GO");
}

/* installing this program over itself: the desktop opens the new file */
static void replaced_self(void)
{
    if (!strcmp(iname, "Veranda Dev.cvt") && !strcmp(idir, "/VERANDA/APPS/Internet")) {
        relaunch = 1;
        event("This copy was replaced: the desktop opens the new one.");
    }
}

static void ask_restart(void)
{
    out("OK restart");
    relaunch = 1;
    event("Restarting: the desktop opens Veranda Dev again.");
}

/* the screen, on request: 128 KB of VERA's memory, raw, after the line */
static void ask_shot(void)
{
    *(volatile unsigned char *)0x9F20 = 0;
    *(volatile unsigned char *)0x9F21 = 0;
    *(volatile unsigned char *)0x9F22 = 0x10;   /* address 0, add 1 after each read */
    shot_left = 131072UL;
    out("VRAM 131072");
    event("Sending the screen.");
}

static void shot_pump(void)
{
    unsigned int n, i;
    if (!shot_left || !session || hang_after || txh + 256 > sizeof txbuf || op != OP_NONE)
        return;
    n = shot_left > 256 ? 256 : (unsigned int)shot_left;
    for (i = 0; i < n; ++i)
        txbuf[txh++] = *(volatile unsigned char *)0x9F23;
    shot_left -= n;
    if (shot_left == 65536UL) {
        *(volatile unsigned char *)0x9F20 = 0;
        *(volatile unsigned char *)0x9F21 = 0;
        *(volatile unsigned char *)0x9F22 = 0x11;
    }
}

/* the new Veranda Dev is on the card: leave, and the desktop opens it */
static void leave_new(void)
{
    unsigned char h;
    modem_stop(1);
    vr_cd(VR_DATA);
    h = FOpen("START.REQ", 'w');
    if (h >= 2) {
        FWrite(h, APP_PATH "\r", sizeof APP_PATH);
        FClose(h);
    }
#ifdef DEV_TEST
    LogText("VDEV RESTART");
#endif
    EnterDeskTop();
}

#pragma rodata-name (pop)
#pragma code-name (pop)

/* the file is whole: it is read back from the card a few hundred bytes at a time from tick (the modem keeps
   being served, and the laptop gets a WAIT every 4 KB: a big file's readback takes longer than the laptop's
   few seconds of patience) and checked; then it is answered (INSTALL: and takes its name) */
static void verify_end(unsigned char readok)
{
    static char b[40];
    unsigned long c = vc ^ 0xFFFFFFFFUL;
    if (!readok || c != fcrc) {
        FDelete(fname);
        inst = 0;
        err("crc: the file on the card is not what was sent (deleted)");
        return;
    }
    strcpy(b, "OK ");
    hex32(c, b + 3);
    if (inst) {                         /* verified: now it takes its name, the old file stays until it has */
        unsigned char r;
        inst = 0;
        r = vr_commit(fname, iname);
        if (r) {
            if (r == VC_LONG)
                FDelete(fname);
            err(vr_commit_text(r));
            return;
        }
        strcat(b, " installed");
        out(b);
        event("Installed (CRC-32 checked on the card; Veranda lists it at its next look).");
        replaced_self();
        return;
    }
    out(b);
    strcpy(b, "Received, CRC-32 ");
    hex32(c, b + 17);
    event(b);
}

static void verify_slice(void)
{
    static char b[20];
    unsigned int n;
    unsigned char k;
    for (k = 0; k < 4; ++k) {
        n = FRead(vh, stage, 256);
        if (n == 0) {
            FClose(vh);
            vh = 0;
            verify_end(1);
            return;
        }
        if (n > 256) {                  /* (a read error) */
            FClose(vh);
            vh = 0;
            verify_end(0);
            return;
        }
        vc = crc32_add(vc, stage, n);
        vgot += n;
    }
    if (vgot >= vnext) {
        vnext = vgot + 4096;
        strcpy(b, "WAIT ");
        ultoa(vgot, b + 5, 10);
        out(b);
    }
}

static void put_end(void)
{
    FClose(fh);
    fh = FOpen(fname, 'r');             /* the card's bytes, read back */
    vc = 0xFFFFFFFFUL;
    vgot = 0;
    vnext = 4096;
    if (fh >= 2) {
        vh = fh;
        fh = 0;
    } else {
        fh = 0;
        verify_end(0);
    }
}

static void write_fail(void)            /* the card did not take the bytes (full?): the rest of the file is dropped */
{
    FClose(fh);
    fh = 0;
    FDelete(fname);
    inst = 0;
    err("the card could not take the file (full?): deleted");
    hang_after = 1;
}

/* FWrite reads the caller's bank. This runs in main RAM: map the hold bank, write $A000, restore. */
static unsigned char hold_write(unsigned char bk, unsigned int n)
{
    unsigned char prev = RAMBANK;
    unsigned char err;
    RAMBANK = bk;
    err = FWrite(fh, (void *)0xA000, n);
    RAMBANK = prev;
    return err;
}

/* stage is below $A000, so bank 0. BankCopy restores the caller's bank (the overlay, during a transfer). */
static void hold_store(const unsigned char *src, unsigned int n)
{
    BankCopy((void *)src, (void *)(0xA000u + (hold_at & 8191u)), n, 0,
             (unsigned char)(hold_bank + (hold_at >> 13)));
    hold_at += n;
}

/* the laptop is waiting on ACK, or the file is complete: nothing new is in flight */
static void hold_flush(void)
{
    unsigned int left = hold_at;
    unsigned char bk = hold_bank;
    while (left && !hang_after) {
        unsigned int n = left > 8192u ? 8192u : left;
        if (hold_write(bk, n)) {
            write_fail();
            break;
        }
        left -= n;
        ++bk;
    }
    hold_at = 0;
}

/* the bytes of a packet (stage, plen): a file's bytes sit in the hold banks until the next 1024-byte
   chunk would not fit (or the file ends), and that write happens before ACK, while the laptop waits.
   With no hold bank, each slice is written at once. A chunk's end is answered with ACK. */
static void put_bytes(void)
{
    static char b[20];
    unsigned int i = 0, n;
    unsigned long left;
    while (i < plen) {
        if (hang_after)
            return;
        if (!sink && (!fh || !fwant)) {
            proto_byte(stage[i++]);     /* overlay 1 is mapped: INSTALL and the other commands live there */
            continue;
        }
        left = fwant - fgot;
        n = plen - i;
        if ((unsigned long)n > left)
            n = (unsigned int)left;
        if (n > CHUNK - chunk)
            n = CHUNK - chunk;
        if (sink)
            sinkcrc = crc32_add(sinkcrc, stage + i, n);
        else if (hold_nb)
            hold_store(stage + i, n);
        else if (FWrite(fh, stage + i, n)) {
            write_fail();
            return;
        }
        i += n;
        fgot += n;
        chunk += n;
        if (fgot == fwant) {
            if (sink)
                sink_done();
            else {
                if (hold_at)
                    hold_flush();
                if (hang_after)
                    return;
                put_end();
            }
        } else if (chunk == CHUNK) {
            chunk = 0;
            if (!sink && hold_nb && hold_at + CHUNK > (unsigned int)hold_nb * 8192u)
                hold_flush();
            if (hang_after)
                return;
            strcpy(b, "ACK ");
            ultoa(fgot, b + 4, 10);
            out(b);
        }
    }
}

static void c_run(char *p)
{
    char *a = word(&p), *b = word(&p);
    unsigned char h;
    unsigned long n = 0;
    unsigned int k;
    if (!okname(a) || !okname(b) || !is_prg(b)) {
        err("RUN <project> <file.PRG>");
        return;
    }
    if (cd_proj(a, 0) || (h = FOpen(b, 'r')) < 2) {
        err("no such file in /DEV/<project>");
        return;
    }
    stage[0] = stage[1] = 0;
    while ((k = FRead(h, stage + (n ? 2 : 0), n ? 254 : 256)) != 0 && k <= 256) {
        n += k;
        if (n > MAXPRG)
            break;
    }
    FClose(h);
    if (n > MAXPRG) {
        err("too big: 38657 bytes at most beside Veranda; a loader PRG under that can load the rest");
        return;
    }
    if (stage[0] != 0x01 || stage[1] != 0x08) {
        err("BASIC cannot RUN this: it does not load at $0801");
        return;
    }
    FDelete("RESULT.TXT");
    strcpy(proj, a);
    strcpy(fname, b);
    strcpy(last, a);
    call_q(cfg_save);
    out("OK run");
    event("Running it: BASIC starts it; Veranda and Veranda Dev come back when it ends.");
    run_after = 1;
    hang_after = 1;
}

#pragma code-name (push, "OVERLAY1")
#pragma rodata-name (push, "OVL1RO")        /* (its strings too: main RAM has no room) */
/*---------------------------------------------------------------- LIST and FETCH: anything on the card */
static void endln(char *d)              /* the line just built at txbuf + txh ends there */
{
    txh += strlen(d);
    txbuf[txh++] = 10;
}

/* The path is the rest of the line (a name may hold spaces), absolute from the card's root ("/VERANDA/APPS",
   "/" the root itself), "/" between names. No empty name, none of only dots (no ".", no ".."), no trailing "/",
   no control byte and none of \ : * ? " = , @ $ (a DOS wildcard or command). The path, or 0 if refused */
static char *fs_path(char *r)
{
    char *s;
    unsigned char c, seg = 0, dots = 0, n;
    while (*r == ' ')
        ++r;
    n = (unsigned char)strlen(r);
    while (n && r[n - 1] == ' ')
        r[--n] = 0;
    if (!n)
        return 0;
    if (*r != '/')
        return 0;
    if (!r[1])
        return r;
    for (s = r + 1;; ++s) {
        c = *s;
        if (!c || c == '/') {
            if (!seg || dots == seg)
                return 0;
            if (!c)
                return r;
            seg = dots = 0;
            continue;
        }
        if (c < ' ' || c == 127 || strchr("\\:*?\"=,@$", c))
            return 0;
        ++seg;
        if (c == '.')
            ++dots;
    }
}

static const char badpath[] = "path: /<folder>/<name> from the card's root";

static void c_list(char *p)
{
    char *a = fs_path(p);
    if (!a) {
        err(badpath);
        return;
    }
    if (ChDir(a)) {
        err("no such folder");
        return;
    }
    if (DirOpen("=L")) {
        err("the folder could not be read");
        return;
    }
    dent[125] = 0;
    lst = lhead = 1;
}

/* the listing goes out as far as the buffer has room: D - <name> and F <size> <name>, in the card's order,
   then END. Each line of the long listing is read as shell/dir.c and apps/disktools/walk.c do: the name
   between quotes, DIR or a type, date, attributes, the size in hex. Built straight into txbuf */
static void list_fill(void)
{
    char *t, *q, *n, *d;
    unsigned char i, dir;
    unsigned long sz;
    while (lst && txh + 220 <= sizeof txbuf) {
        d = (char *)txbuf + txh;
        if (DirNext(dent)) {
            lst = 0;
            out("END");
            return;
        }
        if (lhead) {
            lhead = 0;
            continue;
        }
        t = (char *)dent + 3;
        n = strchr(t, '"');
        if (!n)
            continue;                   /* (the footer) */
        q = strchr(++n, '"');
        if (!q)
            continue;
        *q++ = 0;
        if (!*n || strlen(n) > 62 || (n[0] == '.' && (!n[1] || (n[1] == '.' && !n[2]))))
            continue;
        for (d = n; (unsigned char)*d >= ' '; ++d)
            ;
        if (*d)
            continue;                   /* (a control byte in a name would break the line) */
        d = (char *)txbuf + txh;
        while (*q == ' ')
            ++q;
        dir = q[0] == 'D' && q[1] == 'I' && q[2] == 'R';
        if (*q)
            q += 3;
        while (*q == ' ' || *q == '<')
            ++q;
        if (q[0] >= '0' && q[0] <= '9' && q[4] == '-' && q[7] == '-' && q[13] == ':') {
            q += 19;
            while (*q == ' ')
                ++q;
        }
        sz = 0;
        if (q[0] && q[1] && q[2] == ' ') {
            q += 3;
            for (i = 0; i < 8 && q[i] > ' '; ++i)
                sz = sz << 4 | (q[i] <= '9' ? q[i] - '0' : (q[i] & 15) + 9);
        } else                          /* (no date: the size in KB or MB as listed) */
            sz = (unsigned long)(dent[1] | dent[2] << 8) << (t[0] == 'M' ? 20 : 10);
        if (dir) {
            strcpy(d, "D - ");
        } else {
            strcpy(d, "F ");
            ultoa(sz, d + 2, 10);
            strcat(d, " ");
        }
        strcat(d, n);
        endln(d);
    }
}

/* Where DEL and RMDIR may reach: the one check. Anywhere on the card (Robert, 2026-12-13), but not "/" and not /DEV itself (the
   DOS ignores case, so /dev is /DEV). To confine them again, make this: return !strncmp(a, "/DEV/", 5) && a[5]; */
static unsigned char del_ok(const char *a)
{
    return a[1] && !((a[1] | 32) == 'd' && (a[2] | 32) == 'e' && (a[3] | 32) == 'v' && !a[4]);
}

/* DEL <path> (dir 0): a file; RMDIR <path> (dir 1): an empty folder (the DOS refuses a folder with anything in it). OK or ERR <why> */
static void c_del(char *p, unsigned char dir)
{
    char *a = fs_path(p), *leaf;
    unsigned char h;
    if (!a || !(leaf = strrchr(a, '/'))[1]) {
        err(badpath);
        return;
    }
    if (!del_ok(a)) {
        err("not allowed: / and /DEV stay");
        return;
    }
    h = !ChDir(a);                      /* (1: it is a folder) */
    if (h != dir) {
        err(dir ? "no such folder" : "a folder: use RMDIR");
        return;
    }
    strcpy(msg, dir ? "Removed " : "Deleted ");
    strncat(msg, a, 60);
    *leaf++ = 0;
    if (ChDir(*a ? a : sroot)) {
        err("no such folder");
        return;
    }
    if (dir) {
        RmDir(leaf);
        if (!ChDir(leaf)) {
            err("the folder is not empty (or could not be removed)");
            return;
        }
    } else {
        h = FOpen(leaf, 'r');
        if (h < 2) {
            err("no such file");
            return;
        }
        FClose(h);
        FDelete(leaf);
        h = FOpen(leaf, 'r');
        if (h >= 2) {
            FClose(h);
            err("the file could not be deleted");
            return;
        }
    }
    out("OK");
    event(msg);
}

#define gleaf iname                 /* the file's name, to open it again for its second pass: INSTALL's buffer, free now (and in main RAM: the DOS does not take a name from an overlay's bank) */

/* FETCH <path>: DATA <size> <crc32 hex> and then exactly <size> bytes. The CRC-32 comes first, so the file is
   read twice: first to the end for its CRC-32 (WAIT <bytes> every 4 KB meanwhile, as PUT's check does), then
   again as the modem takes the bytes (gpass 1, 2) */
static void c_fetch(char *p)
{
    char *a = fs_path(p), *leaf;
    if (!a || !(leaf = strrchr(a, '/'))[1]) {
        err(badpath);
        return;
    }
    if (!ChDir(a)) {
        err("a folder: use LIST");
        return;
    }
    strcpy(msg, "Sending ");
    strncat(msg, a, 60);
    *leaf++ = 0;
    if (strlen(leaf) >= sizeof gleaf) {
        err(badpath);
        return;
    }
    strcpy(gleaf, leaf);
    if (ChDir(*a ? a : sroot)) {
        err("no such folder");
        return;
    }
    gh = FOpen(leaf, 'r');
    if (gh < 2) {
        gh = 0;
        err("no such file");
        return;
    }
    FSize(gh);
    gleft = gsize = r0 | (unsigned long)r1 << 16;
    gcrc = 0xFFFFFFFFUL;
    gnext = 4096;
    gpass = 1;
    event(msg);
}

static void get_fill(void)
{
#pragma bss-name (push, "OVL1BSS")
    static char b[24];
#pragma bss-name (pop)
    unsigned int n;
    unsigned char k, why;
    if (gpass == 1) {
        for (k = 0; k < 4 && gleft; ++k) {
            n = FRead(gh, txbuf + txh, gleft > 256 ? 256 : (unsigned int)gleft);     /* (read to nowhere: txh stays) */
            if (n == 0 || n > 256) {
                why = 1; goto cut;
            }
            gcrc = crc32_add(gcrc, txbuf + txh, n);
            gleft -= n;
        }
        if (gleft) {
            if (gsize - gleft >= gnext) {
                gnext += 4096;
                strcpy(b, "WAIT ");
                ultoa(gsize - gleft, b + 5, 10);
                out(b);
            }
            return;
        }
        strcpy(b, "DATA ");
        ultoa(gsize, b + 5, 10);
        strcat(b, " ");
        hex32(gcrc ^ 0xFFFFFFFFUL, b + strlen(b));
        out(b);
        gleft = gsize;
        gpass = 2;
        FClose(gh);                     /* (again from the start: FSeek is not on every DOS, a reopen is) */
        gh = FOpen(gleaf, 'r');
        if (gh < 2) {
            gh = 0;
            why = 2;
            goto cut;
        }
    }
    for (k = 0; k < 4 && gleft && txh + 256 + 16 <= sizeof txbuf; ++k) {
        n = FRead(gh, txbuf + txh, gleft > 256 ? 256 : (unsigned int)gleft);
        if (n == 0 || n > 256) {
            why = 3; goto cut;
        }
        txh += n;
        gleft -= n;
    }
    if (!gleft) {
        FClose(gh);
        gh = 0;
    }
    return;
cut:                                    /* (a read error: the line is hung up, the bytes stop short) */
    strcpy(msg, "FETCH stopped: read error ");
    msg[26] = (char)(48 + why);
    msg[27] = 0;
    event(msg);
    if (gh)
        FClose(gh);
    gh = 0;
    hang_after = 1;
}


#pragma rodata-name (pop)
#pragma code-name (pop)

static void c_get(char *p)
{
    char *a = word(&p);
    unsigned char h;
    unsigned int n;
    static char b[40];
    if (!*a)
        a = last;
    if (!okname(a) || cd_proj(a, 0) || (h = FOpen("RESULT.TXT", 'r')) < 2) {
        out("NONE");
        return;
    }
    n = 0;
    {
        unsigned int k, at;
        out("DATA 00000 00000000");     /* (filled in below) */
        at = txh;
        while (n < 1500 && (k = FRead(h, txbuf + at + n, 1500 - n > 256 ? 256 : 1500 - n)) != 0 && k <= 256)
            n += k;
        FClose(h);
        strcpy(b, "DATA ");
        utoa(n, b + 5, 10);
        strcat(b, " ");
        hex32(crc32_add(0xFFFFFFFFUL, txbuf + at, n) ^ 0xFFFFFFFFUL, b + strlen(b));
        k = strlen(b);
        memmove(txbuf + at - 20 + k + 1, txbuf + at, n);     /* the line made to fit */
        txh = at - 20;
        memcpy(txbuf + txh, b, k);
        txh += k;
        txbuf[txh++] = 10;
        txh += n;
    }
    result_sent = 1;
    event("RESULT.TXT sent to the laptop.");
}

#pragma code-name (push, "OVERLAY2")
#pragma rodata-name (push, "OVL2RO")
#pragma bss-name (push, "OVL2BSS")

static const char *activity(void)
{
    if (!authed)
        return "auth";
    if (fh)
        return "put";
    if (vh)
        return "verify";
    if (gh)
        return "fetch";
    if (lst)
        return "list";
    if (sink)
        return "sink";
    if (shot_left)
        return "shot";
    return "idle";
}

static void c_sess_list(void)
{
    static char b[72];
    unsigned char i;
    unsigned int idle;
    strcpy(b, "S 0 active ");
    utoa(cid, b + strlen(b), 10);
    strcat(b, " ");
    strcat(b, peer[0] ? peer : "-");
    strcat(b, authed ? " 1 " : " 0 ");
    idle = (unsigned int)((ser_frames - tb) / 60);
    utoa(idle, b + strlen(b), 10);
    strcat(b, " ");
    strcat(b, activity());
    out(b);
    for (i = 0; i < nwait; ++i) {
        strcpy(b, "S ");
        b[2] = (char)('1' + i);
        b[3] = 0;
        strcat(b, " queued ");
        utoa(wait_id[i], b + strlen(b), 10);
        strcat(b, " - 0 - wait");
        out(b);
    }
    out("END");
}

static void c_drop(char *p)
{
    char *a = word(&p);
    unsigned char slot;
    if (!*a) {
        err("DROP <slot>|SELF");
        return;
    }
    if (!strcmp(a, "SELF") || !strcmp(a, "0")) {
        out("OK bye");
        hang_after = 1;
        return;
    }
    if ((a[0] == '1' || a[0] == '2') && !a[1]) {
        slot = (unsigned char)(a[0] - '0');
        if (slot > nwait) {
            err("no such slot");
            return;
        }
        add_num("ATH", wait_id[slot - 1]);
        if (slot == 1) {
            wait_id[0] = wait_id[1];
            wait_busy[0] = wait_busy[1];
        }
        --nwait;
        wait_busy[nwait] = 0;
        {
            char d = a[0];              /* a points into pl: save the digit before the reply overwrites it */
            strcpy(pl, "OK dropped ");
            pl[11] = d;
            pl[12] = 0;
            out(pl);
        }
        return;
    }
    if (a[0] >= '0' && a[0] <= '9' && !a[1]) {
        err("no such slot");
        return;
    }
    err("DROP <slot>|SELF");
}

#pragma bss-name (pop)
#pragma rodata-name (pop)
#pragma code-name (pop)

static void proto_line(void)
{
    char *p = pl, *w;
    static char b[96];
    w = word(&p);
    if (!authed) {
        if (!strcmp(w, "AUTH") && !strcmp(word(&p), token)) {
            authed = 1;
            out("OK");
            if (peer[0] && strcmp(laptop, peer)) {
                if (laptop[0])
                    event("Paired address dropped; this one is kept.");
                else
                    event("Paired with this laptop (its address is kept).");
                strcpy(laptop, peer);
                call_q(cfg_save);
                draw_head();
            }
        } else {
            err("auth: the token is wrong");
            hang_after = 1;
        }
        return;
    }
    if (gh || lst) {                    /* (a transfer is going out: the laptop says nothing meanwhile) */
        hang_after = 1;
        return;
    }
    if (!strcmp(w, "PUT")) {
        unsigned char qb = RAMBANK;
        RAMBANK = qbank;
        c_put(p);
        RAMBANK = qb;
    }
    else if (!strcmp(w, "SINK")) c_sink(p);
    else if (!strcmp(w, "LIST")) c_list(p);
    else if (!strcmp(w, "FETCH")) c_fetch(p);
    else if (!strcmp(w, "DEL")) c_del(p, 0);
    else if (!strcmp(w, "RMDIR")) c_del(p, 1);
    else if (!strcmp(w, "INSTALL")) c_install(p);
    else if (!strcmp(w, "RUN")) c_run(p);
    else if (!strcmp(w, "GET")) c_get(p);
    else if (!strcmp(w, "STAT")) {
        strcpy(b, "OK ip=");
        strcat(b, ip);
        strcat(b, " last=");
        strcat(b, last[0] ? last : "-");
        strcat(b, result_there(last) ? " result=1" : " result=0");
        strcat(b, " baud=");
        ultoa((unsigned long)(link_b100 ? link_b100 : 576) * 100UL, b + strlen(b), 10);
        if (link_fail) {
            strcat(b, " fail=");
            ultoa((unsigned long)link_fail * 100UL, b + strlen(b), 10);
        }
        out(b);
    } else if (!strcmp(w, "SWEEP")) {
        sweep_pending = 1;              /* after this session ends: ATB must not go out as a laptop byte */
        out("OK sweep");
        hang_after = 1;
    } else if (!strcmp(w, "STEP")) {
        step_pending = 1;               /* one rung of the ladder, after the laptop has hung up */
        out("OK step");
        hang_after = 1;
    } else if (!strcmp(w, "BYE")) {
        out("OK bye");
        hang_after = 1;
    } else if (!strcmp(w, "RESTART"))
        ask_restart();
    else if (!strcmp(w, "SHOT"))
        ask_shot();
    else if (!strcmp(w, "SESS")) {
        char *a = word(&p);
        if (!strcmp(a, "LIST")) {
            unsigned char qb = RAMBANK;
            RAMBANK = qbank;
            c_sess_list();
            RAMBANK = qb;
        }
        else {
            strcpy(b, "OK wait=");
            utoa(nwait, b + 8, 10);
            out(b);
        }
    } else if (!strcmp(w, "DROP")) {
        unsigned char qb = RAMBANK;
        RAMBANK = qbank;
        c_drop(p);
        RAMBANK = qb;
    }
    else
        err("what? (AUTH PUT SINK INSTALL RUN GET LIST FETCH DEL RMDIR STAT SESS SHOT RESTART DROP BYE)");
}

static void proto_byte(unsigned char c)
{
    static char b[20];
    if (vh)
        return;                         /* (verifying: the laptop is waiting, nothing is due) */
    if (fh) {
        if (fwant) {
            FWrite(fh, &c, 1);          /* (the bytes come a packet at a time: see feed) */
            ++fgot;
            ++chunk;
        }
        if (fgot == fwant) {
            put_end();
            return;
        }
        if (chunk == CHUNK) {
            chunk = 0;
            strcpy(b, "ACK ");
            ultoa(fgot, b + 4, 10);
            out(b);
        }
        return;
    }
    if (c == 10) {
        pl[pll] = 0;
        if (!ptrunc && pll)
            proto_line();
        pll = ptrunc = 0;
    } else if (c != 13) {
        if (pll < sizeof pl - 1)
            pl[pll++] = c;
        else
            ptrunc = 1;
    }
}

/*---------------------------------------------------------------- serial */
static unsigned char lastcr;
static void tick_main(void)
{
    unsigned int n, i, t, spin0 = 0, spins = 0;
    unsigned char c, spinning = 0;
    if (mst == M_OFF || mst == M_GONE)
        return;
again:
    ser_wake();
    if (mst == M_SYNC && ser_sync_new) {
        ser_sync_new = 0;
        nlen = 0;
    }
    while ((n = ser_get(rx, sizeof rx)) != 0) {
        link_bytes += n;                /* overlay BSS: tick() has that bank in */
        for (i = 0; i < n; ++i) {
            if (pst) {
                if (lastcr) {               /* "[ id n crc ]" CR LF: the packet's bytes start after the LF */
                    lastcr = 0;
                    if (rx[i] == 10 && !plen)
                        continue;
                }
                t = n - i;
                if (t > pwant - plen)
                    t = pwant - plen;
                memcpy(stage + plen, rx + i, t);
                plen += t;
                tb = ser_frames;
                i += t - 1;
                if (plen == pwant)
                    packet();
                continue;
            }
            c = rx[i];
            if (c != 10 && c != 13)
                lastcr = 0;
            if (c == 10 && lastcr) {        /* the LF of a CR LF: the line has ended already */
                lastcr = 0;
            } else if (c == 10 || c == 13) {
                lastcr = (c == 13);
                line_in();
                nlen = 0;
            } else if (c >= 32 && c < 127 && nlen < sizeof nl - 1)
                nl[nlen++] = c;
        }
        if (mst == M_SYNC)
            break;
    }
    link_note();
    if (sweep_pending && mst == M_RUN && !session && !pend_cid && !nwait &&
        op == OP_NONE && qi == qn) {
        sweep_pending = 0;              /* the laptop has hung up: climb the rates */
        speed_sweep();
    }
    if ((step_pending || slow_pending) && mst == M_RUN && !session && !pend_cid && !nwait &&
        op == OP_NONE && qi == qn) {
        step_pending = 0;               /* slow_pending stays set: speed_step goes down */
        speed_step();
    }
    if (mst == M_SYNC) {
        c = ser_sync_tick(sreply);
        sreply = 0;
        if (c == 1) {
            mst = M_RUN;
            add("ATE0V1X1Q0&M&D");
            link_b100 = 1152;           /* ser_sync was asked for 115200 */
            ser_fast = 2;
            add("ATS40=254S45=0S0=1S41=0");
            add("ATF3");
            add("ATH");
            add("ATI2");
            add_num("ATA", port);
            say("Listening. Push from the laptop: x16push <this X16's address> <files> --run");
            {
                static char b[30];
                strcpy(b, "LISTENING ");
                utoa(port, b + 10, 10);
                event(b);
            }
        } else if (c == 2) {
            mst = M_GONE;
            say("The modem does not answer (115200 to 9600 baud).");
        }
        return;
    }
    if (session && !hang_after && op != OP_SEND && (gh || lst)) {
        if (txt) {                      /* (what is sent makes room) */
            memmove(txbuf, txbuf + txt, txh - txt);
            txh -= txt;
            txt = 0;
        }
        if (gh)
            get_fill();
        else
            list_fill();
    }
    shot_pump();
    step();
    if (vh && !pst && session)
        verify_slice();
    if (!qn && !op && ip[0] && nlog && !strncmp(logl[0], "LISTENING", 9)) {
        strcpy(logl[0], "Listening (address shown above).");
        draw_head();
        draw_log();
#if defined(DEV_TEST) && DEV_STOP == 1
        LogText("VDEV TEST STOPPED");
        asm("jmp $FFFF");
#endif
    }
    /* A PUT stays here so the next XON (pull_ahead) is sent while this
       packet's payload is still arriving, instead of after a tour of the
       kernel. The card write and the read-back stay outside: pull_ahead
       stops at the chunk, and put_end clears fh before the verify. */
    if (!spinning) {
        spinning = 1;
        spin0 = ser_frames;
    }
    if (fh && session && !hang_after && !vh && !gh && !lst && mst == M_RUN &&
        (pst || ((unsigned int)(ser_frames - spin0) < 30 && ++spins < 8000)))
        goto again;
}

/* the program runs with overlay 1 (LIST, GET, INSTALL: the code that does not fit below $8800) mapped at $A000 */
static void tick(void)
{
    unsigned char b = RAMBANK;
    RAMBANK = obank;
    tick_main();
    RAMBANK = b;
}

static void modem_start(void)
{
    uart = ser_probe();
    if (!uart)
        return;
    bank = BankAlloc(1);
    if (!bank) {
        uart = 0;
        return;
    }
    ser_rxbank = bank;
    hold_nb = 0;
    hold_at = 0;
    if ((hold_bank = BankAlloc(4)) != 0)
        hold_nb = 4;                    /* 32 KB, eight chunks, then one card write */
    else if ((hold_bank = BankAlloc(2)) != 0)
        hold_nb = 2;
    else if ((hold_bank = BankAlloc(1)) != 0)
        hold_nb = 1;
    intFirstVector = VR_FN(SerIrq);
    asideVector = VR_FN(ser_aside);
    ser_fast = 1;
    /* Term's I: IER bits 0 and 2, received data and line status. SerIrq
       already drains the FIFO on any interrupt. The VERA line poll stays. */
    if (ser_open(uart, ser_div(SER_X14, 1152), 0x05)) {
        if (hold_nb) {
            BankFree(hold_bank);
            hold_nb = 0;
        }
        uart = 0;
        return;
    }
    mst = M_SYNC;
    ser_sync(SER_X14, 1152);            /* 115200: the rate the flow-off runs finished at */
}

static void modem_stop(unsigned char reset)
{
    blank_back();
    if (mst == M_OFF)
        return;
    if (reset && mst == M_RUN) {
        sendstr("ATZ\r");               /* the listener closed, the modem's saved settings back */
        while (!ser_sent())
            ;
    }
    ser_stop();
    intFirstVector = 0;
    asideVector = 0;
    if (hold_nb) {
        BankFree(hold_bank);
        hold_nb = 0;
    }
    BankFree(bank);
    mst = M_OFF;
}

/*---------------------------------------------------------------- running a program */
static char script[120], ex1[20], ex2[12];
static unsigned char rb;

static void do_run(void)
{
    unsigned char h, save;
    static char path[24];
    modem_stop(1);
    vr_cd(VR_DATA);                     /* START.REQ: the desktop starts this program again (shell/prg.c) */
    h = FOpen("START.REQ", 'w');
    if (h >= 2) {
        FWrite(h, APP_PATH "\r", sizeof APP_PATH);
        FClose(h);
    }
    strcpy(path, "/DEV/");
    strcat(path, proj);
    strcpy(script, "DOS\"CD:");
    strcat(script, path);
    strcat(script, "\"\rLOAD\"");
    strcat(script, fname);
    strcat(script, "\",8\rRUN\rDOS\"CD:/VERANDA\"\rLOAD\"RBOOT\",8\rRUN\r");
    __asm__("sec");
    __asm__("jsr $FF99");               /* MEMTOP: a = the RAM banks BASIC may use */
    __asm__("sta %v", rb);
    --rb;
    __asm__("sei");
    save = *(unsigned char *)0;
    *(unsigned char *)0 = rb;
    memcpy((void *)0xBF00, script, strlen(script) + 1);
    *(unsigned char *)0 = save;
    __asm__("cli");
    strcpy(ex1, "EXEC$BF00,");
    utoa(rb, ex1 + 10, 10);
    strcpy(ex2, "EXEC");
    utoa((unsigned int)ex1, ex2 + 4, 10);
#ifdef DEV_TEST
    LogText("VDEV RUN");
    LogText(script);
#endif
    r1 = TOBASIC_KEEP;
    ToBASIC(ex2);
}

/*---------------------------------------------------------------- the link (overlay 1: main RAM is full) */
#pragma code-name (push, "OVERLAY1")
#pragma rodata-name (push, "OVL1RO")

static const char badcrc[] = "A packet failed its CRC-8: the session is dropped.";

/* ATL resends the modem's last packet. Sent as a pull: the answer is the packet, not OK.
   Only when the receive ring is empty, so that packet is still the one the modem holds. */
static void ask_atl(void)
{
    char b[8];
    b[0] = 'A';
    b[1] = 'T';
    b[2] = 'L';
    utoa(cid, b + 3, 10);
    add(b);
    qpull = 1;
}

static void pkt_bad(void)
{
    if ((fh || sink) && rtry < 3 && ser_rxhead == ser_rxtail) {
        rtry++;
        ask_atl();
        return;
    }
    event(badcrc);
    hang_after = 1;
    if (link_b100 > 576)
        slow_pending = 1;
}

/* 1: ATL is on its way and the session stays up */
static unsigned char pkt_short(void)
{
    if (rtry >= 3 || ser_rxhead != ser_rxtail)
        return 0;
    rtry++;
    ask_atl();
    return 1;
}

/* named consts: a string literal in here still lands in main RODATA */
static const char k_not[] = "The modem is not up yet.";
static const char k_wait[] = "Wait until the push finishes, then change the speed.";
static const char k_new[] = "The modem answered at the new rate.";
static const char k_back[] = "That rate did not answer. Back at the previous one.";
static const char k_down[] = "The modem did not answer. The card is back at the previous rate.";
static const char k_baud[] = " baud, in ";
static const char k_bps[] = " B/s";
static const char k_oe[] = "  overruns ";

static unsigned char pace_of(unsigned int b100)
{
    if (b100 >= 9216) return 4;         /* 921600: step 4 */
    if (b100 >= 4608) return 3;         /* 460800: step 8 */
    if (b100 >= 1152) return 2;         /* 115200 and 230400: step 15 (about 6 bytes a poll at 115200) */
    return 1;                           /* 57600: step 30 */
}

static void apply_rate(unsigned int b100)
{
    ser_fast = pace_of(b100);
    ser_setdiv(ser_div(SER_X14, b100));
}

static void link_init(void)
{
    link_b100 = 1152;                   /* 115200, the rate Dev opens at */
    link_bps = 0;
    link_bytes = 0;
    link_oe = 0;
    link_arm = 0;
}

static void link_line(void)
{
    unsigned long baud;
    if (!link_b100)
        link_b100 = 576;
    baud = (unsigned long)link_b100 * 100UL;
    ultoa(baud, link_l, 10);
    strcat(link_l, k_baud);
    ultoa(link_bps, link_l + strlen(link_l), 10);
    strcat(link_l, k_bps);
    if (link_oe) {
        strcat(link_l, k_oe);
        utoa(link_oe, link_l + strlen(link_l), 10);
    }
    text(link_l, left + 12, top + 16);
}

static void link_note(void)
{
    unsigned int dt;
    if (!link_arm) {
        link_arm = 1;
        link_t0 = ser_frames;
        link_bytes = 0;
        return;
    }
    dt = ser_frames - link_t0;
    if (dt < 60)
        return;
    link_bps = link_bytes * 60UL / dt;
    link_bytes = 0;
    link_t0 = ser_frames;
    link_oe = ser_oe;
    if (fh)
        return;                         /* drawing the rate is the gap between packets */
    currentMode = SET_BOLD;
    SetPattern(0);
    WRectangle(left + 1, top + 4, right - 1, top + 20);
    link_line();
    currentMode = 0;
}

static void rx_drop(void)
{
    unsigned char b[16];
    while (ser_get(b, sizeof b))
        ;
}

static void send_atb(unsigned int b100)
{
    unsigned int v = b100;
    unsigned char d[5], n = 0;
    ser_byte('A');
    ser_byte('T');
    ser_byte('B');
    do {
        d[n++] = (unsigned char)('0' + v % 10);
        v /= 10;
    } while (v && n < 5);
    while (n)
        ser_byte(d[--n]);
    ser_byte('0');                      /* ATB wants the full baud: two more zeros */
    ser_byte('0');
    ser_byte(13);
}

static unsigned char wait_sent(void)
{
    unsigned int t = ser_frames;
    while (!ser_sent()) {
        if ((unsigned int)(ser_frames - t) > 40)
            return 0;
    }
    return 1;
}

static unsigned char wait_ok(unsigned char frames)
{
    unsigned int t = ser_frames, n, i;
    unsigned char b[16], prev = 0;
    while ((unsigned int)(ser_frames - t) <= frames) {
        n = ser_get(b, sizeof b);
        for (i = 0; i < n; ++i) {
            if (prev == 'O' && (b[i] == 'K' || b[i] == 'k'))
                return 1;
            prev = b[i];
        }
    }
    return 0;
}

/* AT at this rate. 1 if the modem says OK. */
static unsigned char probe_at(unsigned int b100)
{
    apply_rate(b100);
    rx_drop();
    ser_byte('A');
    ser_byte('T');
    ser_byte(13);
    if (!wait_sent())
        return 0;
    return wait_ok(45);
}

/* ATA<port> again: a baud change can drop the listen, and the laptop is coming back. */
static void listen_again(void)
{
    unsigned int v = port;
    unsigned char d[5], n = 0;
    ser_byte('A');
    ser_byte('T');
    ser_byte('A');
    do {
        d[n++] = (unsigned char)('0' + (v % 10));
        v /= 10;
    } while (v && n < 5);
    while (n)
        ser_byte(d[--n]);
    ser_byte(13);
    wait_sent();
    wait_ok(20);
}

/* 1 if the modem answers at nxt. A miss puts the UART back at cur. */
static unsigned char try_rate(unsigned int cur, unsigned int nxt)
{
    unsigned int t;
    rx_drop();
    send_atb(nxt);
    if (!wait_sent())
        return 0;
    if (wait_ok(8)) {                   /* some modems say OK, then switch */
        t = ser_frames;
        while ((unsigned int)(ser_frames - t) < 15)
            ;
        apply_rate(nxt);
        if (probe_at(nxt))
            return 1;
        probe_at(cur);
        return 0;
    }
    apply_rate(nxt);                    /* others answer only at the new rate */
    if (wait_ok(40))
        return 1;
    if (probe_at(cur))
        return 0;
    if (probe_at(nxt))
        return 1;
    apply_rate(cur);
    return 0;
}

static void speed_kept(unsigned int b100, const char *s)
{
    link_b100 = b100;
    link_bytes = 0;
    link_bps = 0;
    link_arm = 0;
    say(s);
    draw_head();
}

/* the next crystal rate. A rate that does not answer is not left on the card. */
static void speed_step(void)
{
    static const unsigned int lad[] = { 576, 1152, 2304, 4608, 9216 };
    unsigned char i, ni = 0, down;
    unsigned int cur, nxt;
    if (!uart || mst != M_RUN) {
        say(k_not);
        return;
    }
    if (session || op != OP_NONE) {
        say(k_wait);
        return;
    }
    down = slow_pending;
    slow_pending = 0;
    cur = link_b100 ? link_b100 : 576;
    if (down) {
        for (i = 1; i < 5; ++i)
            if (lad[i] == cur)
                ni = (unsigned char)(i - 1);
    } else {
        for (i = 0; i < 5; ++i)
            if (lad[i] == cur)
                ni = (unsigned char)((i + 1) % 5);
    }
    nxt = lad[ni];
    if (nxt != cur && try_rate(cur, nxt))
        speed_kept(nxt, k_new);
    else if (!down || nxt != cur)
        speed_kept(cur, k_back);
    listen_again();
}

/* from 57600 upward. The first rate that does not answer is not left on the card. */
static void speed_sweep(void)
{
    static const unsigned int lad[] = { 576, 1152, 2304, 4608, 9216 };
    unsigned char i;
    unsigned int cur;
    char note[56];
    if (!uart || mst != M_RUN) {
        say(k_not);
        return;
    }
    link_fail = 0;
    if (!probe_at(576)) {
        apply_rate(576);
        speed_kept(576, k_down);
        listen_again();
        return;
    }
    cur = 576;
    for (i = 1; i < 5; ++i) {
        if (!try_rate(cur, lad[i])) {
            link_fail = lad[i];
            break;
        }
        cur = lad[i];
    }
    ultoa((unsigned long)cur * 100UL, note, 10);
    strcat(note, " held");
    if (link_fail) {
        strcat(note, ", ");
        ultoa((unsigned long)link_fail * 100UL, note + strlen(note), 10);
        strcat(note, " failed");
    }
    speed_kept(cur, note);
    listen_again();
}

#pragma rodata-name (pop)
#pragma code-name (pop)

/*---------------------------------------------------------------- menus, keys */
static void m_about(void), m_quit(void), m_laptop(void), m_token(void), m_poll(void), m_speed(void);
struct item  { const char *text; unsigned char kind; void *p; };
struct menu2 { unsigned char top, bottom; unsigned int left, right; unsigned char flags; struct item i[2]; };
struct menu4 { unsigned char top, bottom; unsigned int left, right; unsigned char flags; struct item i[4]; };
static struct menu2 app_menu = { 14, 14 + 2 * 14, 0, 170, VERTICAL | 2, {
    { "About " APP_NAME "...", MENU_ACTION, m_about },
    { "\x1f" "Quit\tCtrl Q", MENU_ACTION, m_quit } } };
static struct menu4 set_menu = { 14, 14 + 4 * 14, 0, 210, VERTICAL | 4, {
    { "Laptop's address...\tL", MENU_ACTION, m_laptop },
    { "New token\tT", MENU_ACTION, m_token },
    { "Polling (off by default)\tP", MENU_ACTION, m_poll },
    { "Connection speed\tB", MENU_ACTION, m_speed } } };
static const char *const bar_names[2] = { APP_NAME, "Settings" };
static struct menu2 bar = { 0, 14, 0, 0, HORIZONTAL | UN_CONSTRAINED | 2, {
    { APP_NAME, SUB_MENU, &app_menu },
    { "Settings", SUB_MENU, &set_menu } } };

static void m_about(void)
{
    GotoFirstMenu();
    vr_alert(VA_OK, APP_NAME " 1.0", "Builds pushed from the laptop, run here. Robert Coppedge, with the Veranda SDK.");
}
static void m_quit(void)
{
    GotoFirstMenu();
    modem_stop(1);
    EnterDeskTop();
}
static void m_laptop(void)
{
    GotoFirstMenu();
    entry = E_LAPTOP;
    strcpy(ebuf, laptop);
    elen = strlen(ebuf);
    draw_msg();
}
static void m_token(void)
{
    GotoFirstMenu();
    call_q(new_token);
    call_q(cfg_save);
    draw_head();
    say("A new token: give it to x16push (--token).");
}
static void m_poll(void)
{
    GotoFirstMenu();
    poll ^= 1;
    call_q(cfg_save);
    draw_head();
    say(poll ? "Polling is kept on, but not built yet: the X16 still only listens." : "Polling off: push only.");
}
static void m_speed(void)
{
    GotoFirstMenu();
    call_ovl(speed_step);               /* the kernel's bank is in; the change is in the overlay */
}

static void press(void)
{
    if (mouseData & 0x80)
        return;
    if (vr_win_hit(&win, mouseXPos, mouseYPosW) == VW_XCLOSE)
        m_quit();
}

static void key(void)
{
    unsigned int k = keyData;
    if (entry) {
        if (k == KEY_ESC)
            entry = E_NONE;
        else if (k == 13) {
            entry = E_NONE;
            strcpy(laptop, ebuf);
            call_q(cfg_save);
            draw_head();
        } else if (k == KEY_LEFT) {
            if (elen)
                ebuf[--elen] = 0;
        } else if (((k >= '0' && k <= '9') || k == '.') && elen < 15) {
            ebuf[elen++] = (char)k;
            ebuf[elen] = 0;
        }
        draw_msg();
        return;
    }
    if ((keyDataMods & (2 | KEYM_ARROW)) == 2) {
        if ((k & 0x1F) == ('Q' & 0x1F))
            m_quit();
        return;
    }
    switch (k) {
    case 'l': case 'L': m_laptop(); break;
    case 't': case 'T': m_token(); break;
    case 'p': case 'P': m_poll(); break;
    case 'b': case 'B': m_speed(); break;
    case 'q': case 'Q': m_quit(); break;
    case 'd': case 'D':
        if (session) {
            hang_after = 1;
            event("The session is dropped.");
        }
        break;
    }
}

int main(void)
{
#ifdef DEV_TEST
    unsigned int i;
    for (i = 0; i < 0x1C0; ++i)         /* the C stack's deepest (512 bytes below $8800, as Veranda Update's gate) */
        CSTK[i] = 0xA5;
#endif
    LoadOverlay(1, 0);
    obank = r1L;
    LoadOverlay(2, 0);
    qbank = r1L;
    RAMBANK = obank;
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
    call_ovl(crc_init);                 /* the CRC-8 table is in the overlay's bank */
    {
        unsigned char qb = RAMBANK;
        RAMBANK = qbank;
        cfg_load();
        RAMBANK = qb;
    }
    call_ovl(link_init);
    strcpy(msg, "Looking for the Wi-Fi card...");
    modem_start();
    if (!uart)
        strcpy(msg, "There is no serial card (or the modem's UART does not answer).");
    SetPattern(0);
    WRectangle(left, top, right, bottom);
    draw_head();
    draw_log();
    draw_msg();
    vr_win_status(&win, "Push only: the X16 never asks the laptop", "port 6464");
    theme_menus();
    bar.right = vr_bar_end(bar_names, 2);
    DoMenu((void *)&bar, 0);
    otherPressVec = VR_FN(press);
    keyVector = VR_FN(key);
    appMain = VR_FN(tick);
    LogText("VERANDA DEV RUNNING");
    return 0;
}
