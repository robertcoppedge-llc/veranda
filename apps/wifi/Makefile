# Veranda Wi-Fi (branch robert/wifi): a Veranda application in C, made from the
# Veranda SDK's template/c (MIT, Copyright (c) 2026 Marcin Spoczynski) with
# tools/newapp.py. Our own program; no upstream file is changed to build it.
#
#   make             "Veranda Wi-Fi.cvt" in OUT (default: here), checked
#   make hosttest    the modem parser's unit test on the host (gcc), no X16 needed
#   make clean
#
# SDK: the Veranda SDK (what tools/mkdist.sh leaves in its work folder, or
# "make sdk" in the checkout: build/sdk). tools/wifi/build.sh passes it.
SDK   ?= ../../build/sdk
OUT   ?= .
ifeq ($(wildcard $(SDK)/include/veranda.h),)
  $(error No Veranda SDK in "$(SDK)": build with tools/wifi/build.sh, or make SDK=<sdk>)
endif

NAME  := $(shell sed -n 's/^name *= *//p' app.hdr)
SRC   := main.c
CC65  := cl65 -t none --cpu 65C02 -O -I $(SDK)/include --asm-include-dir $(SDK)/include
PY    := python3 -I -B

all: cvt

$(OUT)/app.bin: $(SRC) $(OUT)/alerticon.c app.hdr
	$(CC65) $(CFLAGS) -C $(SDK)/cfg/app-c.cfg -m $(OUT)/app.map -o $@ $(SRC) $(OUT)/alerticon.c $(EXTRA) $(SDK)/lib/veranda.lib

# the alerts' icon: icon.txt in black and white
$(OUT)/alerticon.c: icon.txt
	$(PY) $(SDK)/tools/vicon.py --alert icon.txt $@

cvt: $(OUT)/app.bin app.hdr icon.pbm icon.txt small.txt tile.txt
	$(PY) $(SDK)/tools/vpack.py --load 0x0801 -o "$(OUT)/$(NAME).cvt" app.hdr $(OUT)/app.bin
	$(PY) $(SDK)/tools/vpack.py --check "$(OUT)/$(NAME).cvt"

clean:
	rm -f *.o $(OUT)/app.bin $(OUT)/app.map $(OUT)/alerticon.c "$(OUT)/$(NAME).cvt"

.PHONY: all cvt clean
