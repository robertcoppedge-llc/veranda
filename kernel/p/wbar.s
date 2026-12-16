; Veranda bank P: where the menu bar's Wi-Fi icon sits.
;
; Bank T's LookClock calls here (x = 0) with kTmp holding cLeft, cTop,
; cX and sX. The icon is 16 pixels left of the speaker. Bank P has no
; room to move it; the shell hides it when that x is on a menu title,
; and does not redraw it over an open menu. The shell asks with x = 5
; (SysPrefs SP_WIFI, byte 0 = 1) and reads the place from bytes 1 and 2.
; The picture is the shell's: this bank has no room for it.

.include "kernel.inc"

.export WifiBar

.segment "BSS"

barX:	.res 2

.segment "CODE"

WifiBar:
	cpx #5
	beq @cmd
	lda kTmp+6
	sec
	sbc #16
	sta barX
	lda kTmp+7
	sbc #0
	sta barX+1
	rts
@cmd:	ldy #0
	lda (kPtr2),y
	beq @z
	iny
	lda barX
	sta (kPtr2),y
	iny
	lda barX+1
	sta (kPtr2),y
@z:	ldx #0
	rts
