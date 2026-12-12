# Veranda Wi-Fi (branch wifi): a Veranda application in C, made from the
# Veranda SDK's template/c (MIT, Copyright (c) 2026 Marcin Spoczynski) with
# tools/newapp.py. Our own program; no upstream file is changed to build it.
#
#   make             "Veranda Wi-Fi.cvt" in OUT (default: here), checked
#   make CFLAGS=-DWIFI_TEST [CFLAGS+=-DWIFI_STOP=n]   the smoke test's build (tools/wifi/smoke.sh)
#   make hosttest    the modem parser's unit test on the host (gcc), no X16 needed
#   make clean
#
# SDK: the Veranda SDK (what tools/mkdist.sh leaves in its work folder, or
# "make sdk" in the checkout: build/sdk). tools/wifi/build.sh passes it.
SDK   ?= ../../build/sdk
OUT   ?= .

NAME  := $(shell sed -n 's/^name *= *//p' app.hdr)
SRC   := main.c wparse.c
CC65  := cl65 -t none --cpu 65C02 -O -I $(SDK)/include --asm-include-dir $(SDK)/include
PY    := python3 -I -B

all: cvt

$(OUT)/app.bin: $(SRC) wparse.h $(OUT)/alerticon.c app.hdr
	$(CC65) $(CFLAGS) -C $(SDK)/cfg/app-c.cfg -m $(OUT)/app.map -o $@ $(SRC) $(OUT)/alerticon.c $(EXTRA) $(SDK)/lib/veranda.lib

# the alerts' icon: icon.txt in black and white
$(OUT)/alerticon.c: icon.txt
	$(PY) $(SDK)/tools/vicon.py --alert icon.txt $@

cvt: $(OUT)/app.bin app.hdr icon.pbm icon.txt small.txt tile.txt
	$(PY) $(SDK)/tools/vpack.py --load 0x0801 -o "$(OUT)/$(NAME).cvt" app.hdr $(OUT)/app.bin
	$(PY) $(SDK)/tools/vpack.py --check "$(OUT)/$(NAME).cvt"

# the modem parser's unit test, on the host
hosttest:
	gcc -Wall -O -o $(OUT)/hosttest hosttest.c wparse.c
	$(OUT)/hosttest

clean:
	rm -f *.o $(OUT)/app.bin $(OUT)/app.map $(OUT)/alerticon.c $(OUT)/hosttest "$(OUT)/$(NAME).cvt"

.PHONY: all cvt hosttest clean
