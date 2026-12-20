/* Veranda shell: <file>.PRG.WRAP (#VERANDA-WRAP 1), overlay 22.
   The sidecar sits beside the PRG, named <full-prg-filename>.WRAP, matched
   case-insensitively by the DOS. Parser: 7-bit ASCII, LF (CR ignored),
   64 chars a line, 2048 bytes read. Overlay 17's Run dialog and overlay
   12's icons call in through XCALL. MIT, Copyright (c) 2026 Robert
   Coppedge. Written with AI assistance. */
#include <veranda.h>
#include <string.h>
#include "shell.h"
#pragma code-name ("OVERLAY22")
#pragma rodata-name ("OVL22RO")
#pragma bss-name ("OVL22BSS")

#define WRAPMAX 2048
#define LINEMAX 64

static char line[LINEMAX + 1];
static unsigned char llen, ltrunc, seen_hdr, bad_hdr;
static unsigned int nread;
static unsigned char fh, have, have_icon, have_small, mode_win;
static char last_dir[PATHMAX + 1], last_name[NAMELEN + 1];
/* (large-folder fix) the last sidecar lookups that found no valid sidecar,
   NW negative answers, so drawing a PRG's icon again (a selection, a
   redraw) does not open and fail again: a failed open reads the whole
   folder on the card. wrapSlot caches a sidecar's icon once it is loaded,
   so only the misses repeat. Cleared when a folder is listed again
   (wrap_scan, lookwrap.c), so a sidecar copied or deleted there is seen. */
#define NW 3
static char no_dir[NW][PATHMAX + 1], no_name[NW][NAMELEN + 1];
static unsigned char no_n, no_i;
static char disp[25], args[33];
static unsigned char icon32[32][32], small16[16][16];
static unsigned char packed[658];
static unsigned char seen_name, seen_mode, seen_args, seen_icon, seen_small;
static unsigned char blk, blk_n, blk_bad, blk_dim;

static unsigned char printable(unsigned char c)
{
    return c >= 32 && c <= 126;
}

static unsigned char iconch(unsigned char c)
{
    return c == '.' || c == 'K' || (c >= 'a' && c <= 'o');
}

static unsigned char colour(unsigned char c)
{
    if (c >= 'a' && c <= 'o')
        return (unsigned char)(c - 'a' + 1);
    return 0;
}

static void reset_parse(void)
{
    llen = ltrunc = seen_hdr = bad_hdr = 0;
    nread = 0;
    have = have_icon = have_small = mode_win = 0;
    disp[0] = args[0] = 0;
    seen_name = seen_mode = seen_args = seen_icon = seen_small = 0;
    blk = blk_n = blk_bad = blk_dim = 0;
}

static void take_name(const char *v)
{
    unsigned char k = 0;
    if (seen_name)
        return;
    seen_name = 1;
    while (*v && k < 24) {
        if (printable((unsigned char)*v))
            disp[k++] = *v;
        ++v;
    }
    disp[k] = 0;
}

static void take_args(const char *v)
{
    unsigned char k = 0;
    if (seen_args)
        return;
    seen_args = 1;
    while (*v && k < 32) {
        if (printable((unsigned char)*v))
            args[k++] = *v;
        ++v;
    }
    args[k] = 0;
}

static void end_block(void)
{
    unsigned char y, x, ok;
    if (!blk)
        return;
    ok = !blk_bad && blk_n == blk_dim;
    if (ok) {
        for (y = 0; y < blk_dim && ok; ++y)
            for (x = 0; x < blk_dim; ++x)
                if (!iconch(blk_dim == 32 ? icon32[y][x] : small16[y][x]))
                    ok = 0;
    }
    if (blk_dim == 32) {
        have_icon = ok;
        seen_icon = 1;
    } else {
        have_small = ok;
        seen_small = 1;
    }
    blk = 0;
}

static void start_block(unsigned char dim)
{
    end_block();
    if ((dim == 32 && seen_icon) || (dim == 16 && seen_small)) {
        blk = 0;
        return;
    }
    blk = 1;
    blk_n = 0;
    blk_bad = 0;
    blk_dim = dim;
}

static void block_line(void)
{
    unsigned char i;
    if (!blk)
        return;
    if (ltrunc || blk_n >= blk_dim || llen != blk_dim) {
        blk_bad = 1;
        if (blk_n < blk_dim)
            ++blk_n;
        return;
    }
    for (i = 0; i < llen; ++i) {
        if (!iconch((unsigned char)line[i]))
            blk_bad = 1;
        if (blk_dim == 32)
            icon32[blk_n][i] = (unsigned char)line[i];
        else
            small16[blk_n][i] = (unsigned char)line[i];
    }
    ++blk_n;
}

static unsigned char is_key(void)
{
    unsigned char i;
    if (!line[0] || line[0] < 'a' || line[0] > 'z')
        return 0;
    for (i = 0; line[i]; ++i) {
        if (line[i] == '=')
            return i > 0 && line[i - 1] != ' ' && line[i + 1] != ' ';
        if (line[i] < 'a' || line[i] > 'z')
            return 0;
    }
    return 0;
}

static void key_line(void)
{
    char *eq = strchr(line, '=');
    if (!eq)
        return;
    *eq++ = 0;
    if (!strcmp(line, "name"))
        take_name(eq);
    else if (!strcmp(line, "mode")) {
        if (!seen_mode) {
            seen_mode = 1;
            mode_win = !strcmp(eq, "windowed");
        }
    } else if (!strcmp(line, "args"))
        take_args(eq);
}

static void rtrim(void)
{
    unsigned char n = llen;
    while (n && line[n - 1] == ' ')
        --n;
    llen = n;
    line[n] = 0;
}

static void finish_line(void)
{
    if (ltrunc)
        line[LINEMAX] = 0;
    else
        line[llen] = 0;
    rtrim();
    if (!seen_hdr) {
        if (!line[0])
            return;
        if (!strcmp(line, "#VERANDA-WRAP 1")) {
            seen_hdr = 1;
            have = 1;
        } else
            bad_hdr = 1;
        return;
    }
    if (!line[0] || line[0] == '#')
        return;
    if (!strcmp(line, "[icon]")) {
        start_block(32);
        return;
    }
    if (!strcmp(line, "[small]")) {
        start_block(16);
        return;
    }
    if (line[0] == '[' || is_key()) {
        end_block();
        if (is_key())
            key_line();
        return;
    }
    if (blk)
        block_line();
}

static void feed(unsigned char c)
{
    if (c == 13)
        return;
    if (c == 10) {
        finish_line();
        llen = ltrunc = 0;
        return;
    }
    if (c < 32 || c > 126) {
        ltrunc = 1;
        return;
    }
    if (llen < LINEMAX)
        line[llen++] = (char)c;
    else
        ltrunc = 1;
}

static void derive_small(void)
{
    unsigned char y, x, i, j, k, ink, none, best, cnt, c;
    unsigned char hist[16];
    if (have_small || !have_icon)
        return;
    for (y = 0; y < 16; ++y)
        for (x = 0; x < 16; ++x) {
            ink = none = 0;
            memset(hist, 0, sizeof hist);
            for (j = 0; j < 2; ++j)
                for (i = 0; i < 2; ++i) {
                    c = icon32[y * 2 + j][x * 2 + i];
                    if (c == 'K')
                        ++ink;
                    else if (c == '.')
                        ++none;
                    else
                        ++hist[colour(c)];
                }
            if (ink >= 2)
                small16[y][x] = 'K';
            else if (none >= 3)
                small16[y][x] = '.';
            else {
                best = 0;
                cnt = 0;
                for (k = 1; k < 16; ++k)
                    if (hist[k] > cnt) {
                        cnt = hist[k];
                        best = k;
                    }
                small16[y][x] = best ? (unsigned char)('a' + best - 1) : 'K';
            }
        }
    have_small = 1;
}

static unsigned char wrap_name_ok(const char *name)
{
    unsigned char n = strlen(name);
    const char *e;
    if (n < 5 || n > 45)
        return 0;
    e = name + n - 4;
    return (e[0] == '.') && ((e[1] | 32) == 'p') && ((e[2] | 32) == 'r') && ((e[3] | 32) == 'g');
}

static void no_put(const char *name)
{
    strcpy(no_name[no_i], name);
    strcpy(no_dir[no_i], (char *)curDirName);
    if (no_n < NW)
        ++no_n;
    if (++no_i == NW)
        no_i = 0;
}

/* 1: a valid #VERANDA-WRAP 1 sidecar for name in the current folder */
unsigned char wrap_load(const char *name)
{
    unsigned char n, i;
    if (!wrap_name_ok(name) || strlen(name) + 5 > NAMELEN)
        return 0;
    if (have && !strcmp(last_name, name) && !strcmp(last_dir, (char *)curDirName))
        return 1;
    for (i = 0; i < no_n; ++i)
        if (!strcmp(no_name[i], name) && !strcmp(no_dir[i], (char *)curDirName))
            return 0;
    reset_parse();
    strcpy(last_name, name);
    strcpy(last_dir, (char *)curDirName);
    strcpy(tmp, name);
    strcat(tmp, ".WRAP");
    fh = FOpen(tmp, 'r');
    if (fh < 2 || fh > 9) {
        no_put(name);
        return 0;
    }
    while (nread < WRAPMAX) {
        n = (unsigned char)(WRAPMAX - nread > 64 ? 64 : WRAPMAX - nread);
        n = (unsigned char)FRead(fh, buf, n);
        if (!n || dosStatus >= 20)
            break;
        nread += n;
        for (i = 0; i < n; ++i)
            feed(buf[i]);
        if (bad_hdr)
            break;
    }
    if (llen || ltrunc)
        finish_line();
    end_block();
    FClose(fh);
    if (!have || bad_hdr) {
        have = 0;
        no_put(name);
        return 0;
    }
    if (!disp[0])
        strcpy(disp, name);
    strcpy(wrapDisp, disp);
    derive_small();
    return 1;
}

const char *wrap_title(const char *name)
{
    if (wrap_load(name) && wrapDisp[0])
        return wrapDisp;
    strcpy(wrapDisp, name);
    return wrapDisp;
}

unsigned char wrap_windowed(const char *name)
{
    return wrap_load(name) && mode_win;
}

static void pack32(void)
{
    unsigned char cx, cy, x, y, ntiles = 0, has, a, b, ink;
    memset(packed, 0, sizeof packed);
    for (cy = 0; cy < 4; ++cy)
        for (cx = 0; cx < 4; ++cx) {
            has = 0;
            for (y = 0; y < 8 && !has; ++y)
                for (x = 0; x < 8; ++x) {
                    a = icon32[cy * 8 + y][cx * 8 + x];
                    if (a != '.' && a != 'K')
                        has = 1;
                }
            if (!has) {
                packed[2 + cy * 4 + cx] = 0x80;
                continue;
            }
            packed[2 + cy * 4 + cx] = ntiles;
            for (y = 0; y < 8; ++y)
                for (x = 0; x < 8; x += 2) {
                    a = colour(icon32[cy * 8 + y][cx * 8 + x]);
                    b = colour(icon32[cy * 8 + y][cx * 8 + x + 1]);
                    packed[146 + ntiles * 32 + y * 4 + (x >> 1)] = (unsigned char)((a << 4) | b);
                }
            ++ntiles;
        }
    packed[0] = ntiles;
    packed[1] = 3;
    for (y = 0; y < 32; ++y)
        for (cx = 0; cx < 4; ++cx) {
            ink = 0;
            for (x = 0; x < 8; ++x)
                if (icon32[y][cx * 8 + x] == 'K')
                    ink |= (unsigned char)(0x80 >> x);
            packed[18 + y * 4 + cx] = ink;
        }
    memcpy(buf, packed, 658);
}

static void pack16(void)
{
    unsigned char cx, cy, x, y, ntiles = 0, has, a, b, ink;
    memset(buf, 0, 165);
    for (cy = 0; cy < 2; ++cy)
        for (cx = 0; cx < 2; ++cx) {
            has = 0;
            for (y = 0; y < 8 && !has; ++y)
                for (x = 0; x < 8; ++x) {
                    a = small16[cy * 8 + y][cx * 8 + x];
                    if (a != '.' && a != 'K')
                        has = 1;
                }
            if (!has) {
                buf[1 + cy * 2 + cx] = 0x80;
                continue;
            }
            buf[1 + cy * 2 + cx] = ntiles;
            for (y = 0; y < 8; ++y)
                for (x = 0; x < 8; x += 2) {
                    a = colour(small16[cy * 8 + y][cx * 8 + x]);
                    b = colour(small16[cy * 8 + y][cx * 8 + x + 1]);
                    buf[37 + ntiles * 32 + y * 4 + (x >> 1)] = (unsigned char)((a << 4) | b);
                }
            ++ntiles;
        }
    buf[0] = ntiles;
    for (y = 0; y < 16; ++y)
        for (cx = 0; cx < 2; ++cx) {
            ink = 0;
            for (x = 0; x < 8; ++x)
                if (small16[y][cx * 8 + x] == 'K')
                    ink |= (unsigned char)(0x80 >> x);
            buf[5 + y * 2 + cx] = ink;
        }
}

/* pack the 32 x 32 (small 0) or 16 x 16 icon into buf; 1 if present */
unsigned char wrap_icon(const char *name, unsigned char small)
{
    if (!wrap_load(name))
        return 0;
    if (small) {
        if (!have_small)
            return 0;
        pack16();
        return 1;
    }
    if (!have_icon)
        return 0;
    pack32();
    return 1;
}

unsigned char wrap_holds(const char *n, const char *f)
{
    unsigned char i;
    for (; *n; ++n) {
        for (i = 0; f[i] && (((n[i] >= 'A' && n[i] <= 'Z') ? n[i] + 32 : n[i]) == ((f[i] >= 'A' && f[i] <= 'Z') ? f[i] + 32 : f[i])); ++i)
            ;
        if (!f[i])
            return 1;
    }
    return 0;
}

void wrap_prompt(const char *name, char *line3)
{
    strcpy(msg, "Run ");
    strcat(msg, wrap_title(name));
    strcat(msg, "?");
    if (wrap_windowed(name))
        strcpy(line3, "Windowed is not ready yet.");
    if (testing) {
        LogText(msg);
        if (wrap_load(name))
            LogText("SHELL WRAP");
    }
}

void wrap_forget(void)
{
    no_n = no_i = 0;
    have = 0;
    last_name[0] = 0;
}

unsigned char wrap_have_icon(const char *dir, const char *name, unsigned char small)
{
    unsigned char ok;
    char saved[PATHMAX + 1];
    strcpy(saved, (char *)curDirName);
    if (ChDir((char *)dir))
        return 0;
    ok = wrap_icon(name, small);
    ChDir(saved);
    return ok;
}

unsigned char wrap_pin(unsigned char i)
{
    unsigned char l, h;
    pin_get(i);
    l = strlen(P.name);
    if (l < 5 || P.name[l - 4] != '.' || (P.name[l - 3] | 32) != 'p' ||
        (P.name[l - 2] | 32) != 'r' || (P.name[l - 1] | 32) != 'g')
        return 0;
    if (ChDir(P.dir))
        return 0;
    h = FOpen(P.name, 'r');
    if (h < 2 || h > 9)
        return 0;
    FClose(h);
    memcpy(tmp, "*Prg        ", 13);
    bput(bDesk, 7808 + i * 12, tmp, 12);
    XCALL(bLook3, ic3_setdock, void (*)(unsigned char))(i);
    return 1;
}
