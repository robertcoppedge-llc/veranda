; Veranda shell: ask the modem "ATI", and a pointer source for the icon test.
;
; wifi_rx fills a buffer (below $A000) with one ATI answer. The UART is
; the card's at $9FE0 (14.7456 MHz: 115200, then 57600). No interrupt and
; no RAM bank: the bytes are read in a loop, and the loop stops on a short
; silence or after about half a second. Stores go through (zp), never an
; indexed store (that would read the receive register).
;
; wifi_src is the test's mouseSource (ICON.TST): the pointer on the icon,
; the button wifiBtn. It lives in the main program, so the interrupt can
; call it whichever bank is mapped.

.include "veranda.inc"

.importzp ptr1
.export _wifi_rx, _wifi_tick, _wifi_src, _wifiX, _wifiBtn

.segment "BSS"

_wifiX:	.res 2
_wifiBtn: .res 1
wxLen:	.res 1
wxGot:	.res 1
wxT0:	.res 1
wxQuiet:	.res 1
wxDv:	.res 1

.segment "CODE"

_wifi_src:
	lda _wifiX
	sta r0
	lda _wifiX+1
	sta r0+1
	lda #8
	sta r1
	stz r1+1
	lda _wifiBtn
	sec
	rts

.segment "OVERLAY20"

; unsigned int __fastcall__ wifi_rx(unsigned char *buf)
; low byte: the count (a 0 follows it). High byte $FF: no UART.
_wifi_rx:
	sta ptr1
	stx ptr1+1
	jsr WxProbe
	bne @uart
	lda #0
	ldx #$FF
	rts
@uart:	lda #8                  ; 115200
	jsr WxAsk
	lda wxLen
	cmp #4
	bcs @out
	lda #16                 ; 57600
	jsr WxAsk
@out:	lda #0
	ldy wxLen
	sta (ptr1),y
	lda wxLen
	ldx #0
	rts

; unsigned char wifi_tick(void): the jiffy, so the desktop can ask again later
_wifi_tick:
	jsr $FFDE
	ldx #0
	rts

; 1 if the scratch register at $9FE7 answers
WxProbe:	lda #$55
	ldy #7
	jsr WxWr
	ldy #7
	jsr WxRd
	cmp #$55
	bne @no
	lda #$AA
	ldy #7
	jsr WxWr
	ldy #7
	jsr WxRd
	cmp #$AA
	beq @yes
@no:	lda #0
	rts
@yes:	lda #1
	rts

; a = the divisor. wxLen = the bytes stored. Waits out the answer.
WxAsk:	sta wxDv
	stz wxLen
	sei                     ; the divisor only: the jiffies need the interrupt
	lda #$83
	ldy #3
	jsr WxWr
	lda wxDv
	ldy #0
	jsr WxWr
	lda #0
	ldy #1
	jsr WxWr
	lda #$03                ; divisor latch off, and no UART interrupt
	ldy #3
	jsr WxWr
	lda #0
	ldy #1
	jsr WxWr
	lda #$07
	ldy #2
	jsr WxWr
	lda #$03                ; DTR and RTS stay up (OUT2 would raise IRQ)
	ldy #4
	jsr WxWr
	cli
	ldx #16                 ; drop whatever was waiting
@dr:	ldy #5
	jsr WxRd
	and #1
	beq @tx
	ldy #0
	jsr WxRd
	dex
	bne @dr
@tx:	ldx #0
@sb:	lda WxCmd,x
	beq @go
	phx
	jsr WxSend
	plx
	inx
	bra @sb
@go:	stz wxGot
	jsr $FFDE               ; jiffies: the emulator delivers bytes on the tick
	sta wxT0
	sta wxQuiet
@lp:	ldy #5
	jsr WxRd
	and #1
	beq @no
	ldy #0
	jsr WxRd
	ldy wxLen
	cpy #180
	bcs @no
	sta (ptr1),y
	inc wxLen
	lda #1
	sta wxGot
	jsr $FFDE
	sta wxQuiet
@no:	lda wxGot
	beq @cap
	jsr $FFDE
	sec
	sbc wxQuiet
	cmp #8                  ; a short silence: the answer has arrived
	bcs @r
@cap:	jsr $FFDE
	sec
	sbc wxT0
	cmp #40                 ; two thirds of a second, then give up
	bcc @lp
@r:	rts

; a byte out, while the transmitter has room
WxSend:	pha
	ldx #0
@w:	ldy #5
	jsr WxRd
	and #$20
	bne @ok
	dex
	bne @w
@ok:	pla
	ldy #0
	; (falls through)

; a to register y. An indexed store would read the receive register.
WxWr:	phy
	pha
	tya
	asl
	tax
	pla
	jsr @j
	ply
	rts
@j:	jmp (WxWTab,x)
WxWTab:	.word @0,@1,@2,@3,@4,@5,@6,@7
@0:	sta $9FE0
	rts
@1:	sta $9FE1
	rts
@2:	sta $9FE2
	rts
@3:	sta $9FE3
	rts
@4:	sta $9FE4
	rts
@5:	sta $9FE5
	rts
@6:	sta $9FE6
	rts
@7:	sta $9FE7
	rts

; register y to a
WxRd:	tya
	tax
	lda $9FE0,x
	rts

.segment "OVL20RO"

WxCmd:	.byte "ATI", 13, 0
