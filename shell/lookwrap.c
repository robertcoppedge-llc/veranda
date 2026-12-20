/* Veranda shell: PRG sidecar icons for Look 3 (overlay 23).
   Overlay 12 is full, so the wrap lookup and the 16 x 16 sidecar draw
   live here and call look3.c for the colour-icon cache. */
#include <veranda.h>
#include <string.h>
#include "shell.h"
extern char k3buf[13];
#pragma code-name ("OVERLAY23")
#pragma rodata-name ("OVL23RO")
#pragma bss-name ("OVL23BSS")

#define NSLOT 48

extern unsigned char ic3_find(const char *k);
extern unsigned char ic3_loadk(const char *k);
extern unsigned int ic3_alloc4(void);
extern void ic3_put4(unsigned int t);
extern void ic3_map(unsigned char x, unsigned char y, unsigned char lo, unsigned char hi);
extern unsigned char ic3_noev(void);

typedef unsigned char (*FHAVE)(const char *, const char *, unsigned char);

static unsigned int smTWrap;
static char smWrapName[NAMELEN + 1];
char ic3sKey[48][12];

void ic3_keyput(unsigned char s, const char *k)
{
    memcpy(ic3sKey[s], k, 12);
}

void ic3_keyget(unsigned char s)
{
    memcpy(k3buf, ic3sKey[s], 12);
}

void ic3_keyff(unsigned char s)
{
    memset(ic3sKey[s], 0xFF, 12);
}

unsigned char ic3_keyeq(unsigned char s, const char *k)
{
    return !memcmp(ic3sKey[s], k, 12);
}

static void wrapKey(char *k, const char *name)
{
    unsigned char i, n = 0;
    k[0] = '*';
    k[1] = 'W';
    for (i = 0; name[i] && n < 10; ++i, ++n)
        k[2 + n] = name[i] | (name[i] >= 'A' && name[i] <= 'Z' ? 32 : 0);
    while (n < 10)
        k[2 + n++] = ' ';
}

unsigned char wrap_slot(unsigned char w, unsigned char i)
{
    char key[12];
    const char *name, *dir;
    unsigned char s;
    if (XCALL(bLook3, ic3_noev, unsigned char (*)(void))())
        return NSLOT;
    if (w < 2) {
        name = E.name;
        dir = wins[w].path;
    } else if (w == 2 && i < MAXPINS) {
        pin_get(i);
        name = P.name;
        dir = P.dir;
    } else
        return NSLOT;
    wrapKey(key, name);
    s = XCALL(bLook3, ic3_find, unsigned char (*)(const char *))(key);
    if (s < NSLOT)
        return s;
    /* (large-folder fix) a window's folder whose listing had no ".WRAP": no
       sidecar, and no failed FOpen, which reads the whole folder on the card */
    if (w < 2 && wins[w].wrapAny == 1)
        return NSLOT;
    if (!XCALL(bWrap, wrap_have_icon, FHAVE)(dir, name, 0))
        return NSLOT;
    s = XCALL(bLook3, ic3_loadk, unsigned char (*)(const char *))(key);
    if (front < NWIN)
        ChDir(wins[front].path);
    return s;
}

unsigned char wrap_sm(unsigned char w)
{
    if (w >= 2)
        return 0;
    if (wins[w].wrapAny == 1)           /* (large-folder fix: as wrap_slot) */
        return 0;
    if (!XCALL(bWrap, wrap_have_icon, FHAVE)(wins[w].path, E.name, 1))
        return 0;
    if (front < NWIN)
        ChDir(wins[front].path);
    return 1;
}

unsigned char wrap_smdraw(unsigned char cx, unsigned int y, unsigned char ink)
{
    unsigned char k, m, lo, hi;
    unsigned int o;
    if (!smTWrap || strcmp(smWrapName, E.name)) {
        if (!(smTWrap = XCALL(bLook3, ic3_alloc4, unsigned int (*)(void))()))
            return 0;
        XCALL(bLook3, ic3_put4, void (*)(unsigned int))(smTWrap);
        strcpy(smWrapName, E.name);
    }
    if (ink) {
        memcpy(tileBuf, buf + 5, 32);
        WBitmapUp(tileBuf, cx, 2, y, 0x8000 | 16);
        return 1;
    }
    memcpy(tileBuf, buf + 1, 4);
    y >>= 3;
    for (k = 0; k < 4; ++k) {
        m = tileBuf[k];
        lo = hi = 0;
        if (!(m & 0x80)) {
            o = smTWrap + (m & 3);
            lo = (unsigned char)o;
            hi = (unsigned char)(12 << 4 | o >> 8 | (m & 0x30) >> 2);
        }
        XCALL(bLook3, ic3_map, void (*)(unsigned char, unsigned char, unsigned char, unsigned char))(cx + (k & 1), (unsigned char)y + (k >> 1), lo, hi);
    }
    return 1;
}

void wrap_smreset(void)
{
    smTWrap = 0;
    smWrapName[0] = 0;
}
