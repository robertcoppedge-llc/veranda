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
.export _wifi_rx, _wifi_begin, _wifi_pump, _wifi_got, _wifi_tick, _wifi_src, _wifiX, _wifiBtn

.segment "BSS"

_wifiX:	.res 2
_wifiBtn: .res 1
wxPtr:	.res 2
wxLen:	.res 1
wxGot:	.res 1
wxT0:	.res 1
wxQuiet:	.res 1
wxDv:	.res 1
wxDi:	.res 1
wxSt:	.res 1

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

; The desktop calls wifi_begin once, then wifi_pump once each time it
; goes idle. A pump only reads what is already in the UART and returns.
; It does not wait on the jiffy: that wait was the hourglass (the main
; loop stood still longer than the busy pointer's 20 frames, and a click
; in that gap was already up when the loop ran again).
;
; Rates, divisor for the 14.7456 MHz crystal (921600 / baud): 57600, 115200,
; 230400, 460800, 921600. The first answer of a few bytes wins.
;
; unsigned char __fastcall__ wifi_begin(unsigned char *buf)
; 0: a query is in progress. 1: no UART (nothing to pump).
_wifi_begin:
	sta wxPtr
	stx wxPtr+1
	jsr WxProbe
	bne @uart
	stz wxSt
	lda #1
	ldx #0
	rts
@uart:	stz wxDi
	jsr WxArm
	lda #0
	ldx #0
	rts

; unsigned char wifi_pump(void)
; 0: still waiting. 1: finished (wifi_got is the count).
_wifi_pump:
	lda wxSt
	beq @idle
	jsr WxPtr
	jsr WxTake
	lda wxGot
	beq @cap
	jsr $FFDE
	sec
	sbc wxQuiet
	cmp #4                  ; a short quiet: the answer has arrived
	bcc @cap
	lda wxLen
	cmp #4                  ; a few bytes, not a fragment
	bcs @ok
@cap:	jsr $FFDE
	sec
	sbc wxT0
	cmp #12                 ; a fifth of a second at this rate, then the next
	bcc @busy
	lda wxLen
	cmp #4
	bcs @ok
	ldx wxDi
	inx
	lda WxDv,x
	beq @ok                 ; no further rate
	stx wxDi
	jsr WxArm
@busy:	lda #0
	ldx #0
	rts
@ok:	stz wxSt
	lda #0
	ldy wxLen
	sta (ptr1),y
	lda #1
	ldx #0
	rts
@idle:	lda #0
	ldx #0
	rts

; unsigned int wifi_got(void): the byte count from the finished query.
_wifi_got:
	lda wxLen
	ldx #0
	rts

; unsigned int __fastcall__ wifi_rx(unsigned char *buf)
; Boot only: the same query, waited out here (the desktop is not up yet).
; Low byte: the count (a 0 follows it). High byte $FF: no UART.
_wifi_rx:
	jsr _wifi_begin
	cmp #0
	beq @w
	lda #0
	ldx #$FF
	rts
@w:	jsr _wifi_pump
	cmp #0                  ; the return does ldx #0, and that sets Z
	beq @w
	jmp _wifi_got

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

; ptr1 = the caller's buffer (kept in BSS: zp does not survive the next call)
WxPtr:	lda wxPtr
	sta ptr1
	lda wxPtr+1
	sta ptr1+1
	rts

; arm the rate WxDv[wxDi] and send ATI. wxSt = 1.
WxArm:	ldx wxDi
	lda WxDv,x
	sta wxDv
	stz wxLen
	stz wxGot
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
@go:	jsr WxPtr
	jsr $FFDE
	sta wxT0
	sta wxQuiet
	lda #1
	sta wxSt
	rts

; bytes already waiting, into the buffer. Does not spin.
WxTake:	ldx #16
@lp:	ldy #5
	jsr WxRd
	and #1
	beq @r
	ldy #0
	jsr WxRd
	ldy wxLen
	cpy #180
	bcs @r
	sta (ptr1),y
	inc wxLen
	lda #1
	sta wxGot
	jsr $FFDE
	sta wxQuiet
	dex
	bne @lp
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
; 57600, 115200, 230400, 460800, 921600 (921600 / baud), then stop
WxDv:	.byte 16, 8, 4, 2, 1, 0
