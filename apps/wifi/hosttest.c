/* Veranda Wi-Fi: the host test of wparse.c (gcc; "make hosttest").
   MIT, Copyright (c) 2026 Robert Coppedge. */
#include <stdio.h>
#include <string.h>
#include "wparse.h"

static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); ++fails; } } while (0)

int main(void)
{
    char s[40], ip[20], pw[70];
    int r;
    unsigned char l;
    CHECK(wp_scan("Neighbours-2.4 (-71)*", s, &r, &l) && !strcmp(s, "Neighbours-2.4") && r == -71 && l == 1);
    CHECK(wp_scan("CoffeeShop (-80) ", s, &r, &l) && !strcmp(s, "CoffeeShop") && r == -80 && l == 0);
    CHECK(wp_scan("Mesh Node (2) (-66)*", s, &r, &l) && !strcmp(s, "Mesh Node (2)") && r == -66);
    CHECK(!wp_scan("OK", s, &r, &l));
    CHECK(!wp_scan("(-50)*", s, &r, &l));
    CHECK(!wp_scan("x (abc)", s, &r, &l));
    CHECK(wp_bars(-48) == 4 && wp_bars(-60) == 3 && wp_bars(-71) == 2 && wp_bars(-90) == 1);
    CHECK(wp_ssid_ok("Pringles") && !wp_ssid_ok("a,b") && !wp_ssid_ok("a\"b") && !wp_ssid_ok(""));
    CHECK(wp_pw_ok("crunchy123") && !wp_pw_ok("x\"y"));
    CHECK(wp_banner("CONNECTED TO Pringles (192.168.4.77)", s, ip) == WP_JOINED && !strcmp(s, "Pringles") && !strcmp(ip, "192.168.4.77"));
    CHECK(wp_banner("ERROR ON Pringles", s, ip) == WP_FAILED && !strcmp(s, "Pringles"));
    CHECK(wp_banner("INITIALIZED", s, ip) == WP_NONE);
    CHECK(wp_banner("READY.", s, ip) == 0);
    CHECK(wp_known("Pringles|crunchy123", s, pw) && !strcmp(s, "Pringles") && !strcmp(pw, "crunchy123"));
    CHECK(wp_known("Open|", s, pw) && pw[0] == 0);
    CHECK(!wp_known("nobar", s, pw));
    printf(fails ? "hosttest: %d failed\n" : "hosttest: all passed\n", fails);
    return fails != 0;
}
