/* VDTEST.PRG: the smoke test's program for Veranda Dev (tools/wifi/devsmoke.sh). It prints a
   line, writes RESULT.TXT next to itself and goes back to BASIC (READY.), which is the clean quit
   Veranda needs to come back. MIT, Copyright (c) 2026 Robert Coppedge. */
#include <stdio.h>
#include <string.h>
#include <cbm.h>

/* cc65's cx16 charmap turns lowercase ASCII into unshifted PETSCII (A-Z, which is ASCII on the
   card) and uppercase into shifted PETSCII: the strings are lowercase so the card gets plain text */
static const char res[] = "vdev test prg ran ok\r\nsum 1+2+3=6\r\n";

int main(void)
{
    puts("vdtest: writing result.txt");
    if (cbm_open(2, 8, 2, "result.txt,s,w") == 0) {
        cbm_write(2, res, sizeof res - 1);
        cbm_close(2);
    }
    puts("vdtest: done, back to basic");
    return 0;
}
