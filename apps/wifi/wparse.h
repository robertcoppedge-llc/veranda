/* Veranda Wi-Fi: the modem's lines read. MIT, Copyright (c) 2026 Robert Coppedge. */
#ifndef WPARSE_H
#define WPARSE_H
#define WP_SSID 32
#define WP_PW   63
#define WP_JOINED 1
#define WP_FAILED 2
#define WP_NONE   3
unsigned char wp_scan(const char *line, char *ssid, int *rssi, unsigned char *lock);
unsigned char wp_bars(int rssi);
unsigned char wp_ssid_ok(const char *s);
unsigned char wp_pw_ok(const char *s);
unsigned char wp_banner(const char *line, char *ssid, char *ip);
unsigned char wp_known(const char *line, char *ssid, char *pw);
#endif
