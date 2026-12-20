# Veranda Help, a Veranda application in C
#   make        Help.cvt (against the installed SDK)
#   make test   test build (logs views and captures screenshots if HELP.TST exists)
SDK      ?= ../../build/sdk
OUT      ?= .
BUILD    ?= $(shell git -C $(CURDIR) rev-parse --short HEAD 2>/dev/null || echo unknown)
RELEASE  ?= $(or $(VERANDA_VERSION),$(shell cat $(CURDIR)/../../VERSION 2>/dev/null),1.0.8)
CC65     := cl65 -t none --cpu 65C02 -O -I $(SDK)/include --asm-include-dir $(SDK)/include
SRC      := help.c ../sysui/sysui.c

all: $(OUT)/Help.cvt

$(OUT)/help.bin: $(SRC) guide.h ../sysui/sysui.h app.hdr
	$(CC65) $(CFLAGS) -DVR_BUILD='"$(BUILD)"' -DVR_RELEASE='"$(RELEASE)"' -C $(SDK)/cfg/app-c.cfg -Wl -D,__STACKSIZE__=0x0400 -m $(OUT)/help.map -o $@ $(SRC) $(SDK)/lib/veranda.lib

$(OUT)/Help.cvt: $(OUT)/help.bin icon.pbm tile.txt icon.txt
	python3 -I -B $(SDK)/tools/vpack.py --load 0x0801 -o $@ app.hdr $(OUT)/help.bin

test:
	rm -f $(OUT)/help.bin
	$(MAKE) OUT=$(OUT) CFLAGS="-DHELP_TEST" all

clean:
	rm -f *.o ../sysui/*.o help.bin help.map Help.cvt

.PHONY: all test clean
