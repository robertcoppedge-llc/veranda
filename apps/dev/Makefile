# Veranda Dev (branch wifi, phase 3): a Veranda application in C, made from the
# Veranda SDK's template/c (MIT, Copyright (c) 2026 Marcin Spoczynski) with
# tools/newapp.py. Our own program; no upstream file is changed to build it.
#
#   make             "Veranda Wi-Fi.cvt" in OUT (default: here), checked
#   make CFLAGS=-DDEV_TEST [CFLAGS+=-DDEV_STOP=n]   the smoke test's build (tools/wifi/devsmoke.sh)
#   make clean
#
# Overlay 1 (banked, app.hdr: overlays = banked; the SDK's cfg/app-c-ovl.cfg) holds the code that does not fit
# below $8800: LIST, FETCH, DEL, RMDIR and INSTALL (main.c, #pragma code-name OVERLAY1); main() maps it for good.
# Overlay 2 holds the queue commands (BUSY, SESS LIST, DROP), PUT, and the settings file.
#
# The C stack is 512 bytes (the template's 2 KB left no room for the subfolder code; the test build
# reports its deepest, VDEV CSTACK, as Veranda Update's gate does).
#
# SDK: the Veranda SDK (what tools/mkdist.sh leaves in its work folder, or
# "make sdk" in the checkout: build/sdk). tools/wifi/build.sh passes it.
SDK   ?= ../../build/sdk
OUT   ?= .

NAME  := $(shell sed -n 's/^name *= *//p' app.hdr)
SRC   := main.c
CC65  := cl65 -t none --cpu 65C02 -O -I $(SDK)/include --asm-include-dir $(SDK)/include
PY    := python3 -I -B

all: cvt

$(OUT)/app.bin: $(SRC) $(OUT)/alerticon.c app.hdr
	$(CC65) $(CFLAGS) -C $(SDK)/cfg/app-c-ovl.cfg -Wl -D,__STACKSIZE__=0x0200 -m $(OUT)/app.map -o $@ $(SRC) $(OUT)/alerticon.c $(EXTRA) $(SDK)/lib/veranda.lib

# the alerts' icon: icon.txt in black and white
$(OUT)/alerticon.c: icon.txt
	$(PY) $(SDK)/tools/vicon.py --alert icon.txt $@

cvt: $(OUT)/app.bin app.hdr icon.pbm icon.txt small.txt tile.txt
	$(PY) $(SDK)/tools/vpack.py --load 0x0801 -o "$(OUT)/$(NAME).cvt" app.hdr $(OUT)/app.bin $(OUT)/app.bin.1 $(OUT)/app.bin.2
	$(PY) $(SDK)/tools/vpack.py --check "$(OUT)/$(NAME).cvt"

clean:
	rm -f *.o $(OUT)/app.bin $(OUT)/app.bin.* $(OUT)/app.map $(OUT)/alerticon.c "$(OUT)/$(NAME).cvt"

.PHONY: all cvt clean
