/* Veranda Wi-Fi: the modem's lines read (no Veranda calls: also built on the
   host by "make hosttest"). MIT, Copyright (c) 2026 Robert Coppedge.
   Zimodem's formats (github.com/bozimmerman/Zimodem, zcommand.ino; read):
   ATW: "SSID (RSSI)" then '*' (encrypted) or ' '; ATI: "CONNECTED TO s (ip)",
   "ERROR ON s" or "INITIALIZED". */
#include <string.h>
#include "wparse.h"

/* a scan line; 1 if it is one */
unsigned char wp_scan(const char *line, char *ssid, int *rssi, unsigned char *lock)
{
    const char *p, *e;
    unsigned char n;
    int v = 0;
    unsigned char neg = 0;
    e = line + strlen(line);
    while (e > line && e[-1] == ' ')
        --e;
    *lock = 0;
    if (e > line && e[-1] == '*') {
        *lock = 1;
        --e;
    }
    while (e > line && e[-1] == ' ')
        --e;
    if (e == line || e[-1] != ')')
        return 0;
    p = e - 1;
    while (p > line && *p != '(')
        --p;
    if (*p != '(' || p == line || p[-1] != ' ')
        return 0;
    {
        const char *q = p + 1;
        if (*q == '-') { neg = 1; ++q; }
        if (q == e - 1)
            return 0;
        for (; q < e - 1; ++q) {
            if (*q < '0' || *q > '9')
                return 0;
            v = v * 10 + (*q - '0');
        }
    }
    *rssi = neg ? -v : v;
    n = (unsigned char)(p - 1 - line);
    if (n == 0 || n > WP_SSID)
        return 0;
    memcpy(ssid, line, n);
    ssid[n] = 0;
    return 1;
}

unsigned char wp_bars(int rssi)
{
    if (rssi >= -55) return 4;
    if (rssi >= -65) return 3;
    if (rssi >= -75) return 2;
    return 1;
}

/* a name Zimodem's ATW"SSID,PASSWORD" can take: 1..32, no comma, no quote */
unsigned char wp_ssid_ok(const char *s)
{
    unsigned char n = (unsigned char)strlen(s);
    if (n == 0 || n > WP_SSID)
        return 0;
    return strchr(s, ',') == 0 && strchr(s, '"') == 0;
}

/* a password ATW can take: up to 63, no quote */
unsigned char wp_pw_ok(const char *s)
{
    return strlen(s) <= WP_PW && strchr(s, '"') == 0;
}

/* ATI's Wi-Fi line: WP_JOINED (ssid, ip), WP_FAILED (ssid), WP_NONE, else 0 */
unsigned char wp_banner(const char *line, char *ssid, char *ip)
{
    const char *p;
    unsigned char n;
    if (!strncmp(line, "CONNECTED TO ", 13)) {
        line += 13;
        p = strrchr(line, '(');
        if (!p || p == line)
            return 0;
        n = (unsigned char)(p - 1 - line);
        if (n > WP_SSID) n = WP_SSID;
        memcpy(ssid, line, n);
        ssid[n] = 0;
        ++p;
        n = 0;
        while (*p && *p != ')' && n < 15)
            ip[n++] = *p++;
        ip[n] = 0;
        return WP_JOINED;
    }
    if (!strncmp(line, "ERROR ON ", 9)) {
        strncpy(ssid, line + 9, WP_SSID);
        ssid[WP_SSID] = 0;
        ip[0] = 0;
        return WP_FAILED;
    }
    if (!strcmp(line, "INITIALIZED")) {
        ssid[0] = ip[0] = 0;
        return WP_NONE;
    }
    return 0;
}

/* a WIFI.LST line "ssid|password"; 1 if it is one */
unsigned char wp_known(const char *line, char *ssid, char *pw)
{
    const char *bar = strchr(line, '|');
    unsigned char n;
    if (!bar)
        return 0;
    n = (unsigned char)(bar - line);
    if (n == 0 || n > WP_SSID || strlen(bar + 1) > WP_PW)
        return 0;
    memcpy(ssid, line, n);
    ssid[n] = 0;
    strcpy(pw, bar + 1);
    return 1;
}
