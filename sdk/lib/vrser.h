/* vrser: a 16C550 UART on the expansion bus, polled from the interrupt,
   for Veranda applications (lib/veranda.lib; DECISIONS V98). Veranda
   Term's driver (V41, V91, V94), shared: Term and vrnet (vrnet.h) link
   it. MIT licence.

   The interrupt half, SerIrq (vrser.s), is the program's intFirstVector:
   it reads the UART from VERA's line interrupt, 8 times a frame (16 with
   ser_fast), into an 8 KB receive ring at $A000 of RAM bank ser_rxbank,
   and sends from a 256-byte transmit ring. The UART's own interrupt is
   off unless ser_open is asked for it. ser_frames counts the frames
   (60 a second) while SerIrq is installed: the timers' clock.

   A program using it directly:
       ser_rxbank = BankAlloc(1);
       intFirstVector = VR_FN(SerIrq);
       asideVector = VR_FN(ser_aside);    (the switcher: V91)
       ser_open(0xE0, ser_div(SER_X14, 576), 0);   (57600 baud, $9FE0)
   then from appMain: ser_wake() first, ser_get() and ser_byte(); before
   it quits: ser_stop(), intFirstVector = 0. Around a desk accessory
   (GetFile): ser_pause(), ser_resume(). */
#ifndef VRSER_H
#define VRSER_H

/* the interrupt half (vrser.s) */
void SerIrq(void);
extern volatile unsigned char ser_on;           /* 0 off, 1 the 16C550, 2 the script */
extern volatile unsigned char ser_lo;           /* the UART's address: $9F00 + ser_lo */
extern volatile unsigned char ser_rxbank;       /* the receive ring's RAM bank (8 KB) */
extern volatile unsigned char ser_mcr, ser_ier, ser_flow;
/* 0: step 60 (Term). 1: step 30 (57600 and 115200). 2: step 15 (230400).
   3: step 8 (460800). 4: step 4 (921600). Set before ser_open. The 16-byte
   FIFO still has the vertical-blank gap: 460800 and 921600 can overrun. */
extern volatile unsigned char ser_fast;
extern volatile unsigned int ser_rxhead, ser_rxtail;
extern volatile unsigned int ser_lost;          /* bytes lost: the ring was full */
extern volatile unsigned int ser_oe;            /* overruns the chip reported */
extern volatile unsigned int ser_frames;        /* frames, while SerIrq is installed */
/* (V213) ser_frames read whole (the interrupt can come between the two
   bytes of a C read of it, as its low byte carries: 256 frames late) */
unsigned int ser_now(void);
/* (V635) and every C read of ser_frames is one: the programs read it in
   two halves still (Claude, Ask, FTP, IRC, Gopher, vrsync.c), and a carry
   between them put a deadline 256 frames ahead */
#define ser_frames (ser_now())
extern volatile unsigned int ser_polls;
extern volatile unsigned char ser_txbuf[256];
extern volatile unsigned char ser_txhead, ser_txtail;
/* the script back-end (gates): ser_send bytes from $A000 of bank ser_sbank
   on (across banks), ser_rate a frame; what is sent into ser_logbank */
extern volatile unsigned char ser_sbank, ser_rate, ser_logbank;
extern volatile unsigned int ser_saddr, ser_send, ser_logpos;

/* the crystal, in Hz / 1600 (ser_div's unit): TexElec's Serial & ESP32
   Network Card has 14.7456 MHz (V91), PC-style cards 1.8432 */
#define SER_X14 9216
#define SER_X1  1152

/* the divisor for baud / 100 (576: 57600) at crystal x (Hz / 1600) */
unsigned int __fastcall__ ser_div(unsigned int x, unsigned int baud100);
/* 1 if a 16C550's scratch register answers at $9F00 + lo */
unsigned char __fastcall__ ser_at(unsigned char lo);
/* (V710-V712, vrprobe.s) the modem's UART ($9F00 + it), or 0: the
   address the user chose (ser_saved) if a UART answers there, else $9FE0
   (TexElec's factory address), else the first UART at $9F60-$9FF0 by $10
   (the card's DIP switches; its DE9 port is 8 above). ser_how says which.
   A serial MIDI card has the same UART: nothing tells them apart without
   asking the modem, which vrnet does (V711: with SER_SCAN, the next
   UART when the modem does not answer, and that one saved) */
unsigned char ser_probe(void);
extern unsigned char ser_how;
#define SER_NONE     0                  /* no UART */
#define SER_SAVED    1                  /* the address chosen (MODEM.CFG) */
#define SER_FACTORY  2                  /* $9FE0 */
#define SER_SCAN     3                  /* the first of $9F60-$9FF0 */
/* the next UART after $9F00 + lo in that order ($9FE0 first, then the
   rest from $9F60; lo 0: the first); 0 none */
unsigned char __fastcall__ ser_next(unsigned char lo);
/* the address chosen for the modem: MODEM.CFG in the system's data
   folder (VR_DATAPATH), the line "9FE0" ("9F00": none); 0 none */
unsigned char ser_saved(void);
/* lo saved as the modem's address for every program (0: "9F00", none
   chosen); 0 ok */
unsigned char __fastcall__ ser_save(unsigned char lo);
/* the 16C550 at $9F00 + lo, 8N1 at divisor d, FIFOs on, DTR RTS OUT2;
   ier: its own interrupt (0: polled only, the default on TexElec's card,
   V94; 5: receive data and line status); the rings emptied; 0 ok, 1 no
   UART answers there */
unsigned char __fastcall__ ser_open(unsigned char lo, unsigned int d, unsigned char ier);
/* the script back-end instead (ser_on 2) */
void ser_script(void);
/* the divisor changed (the FIFOs cleared; IER kept) */
void __fastcall__ ser_setdiv(unsigned int d);
void ser_stop(void);            /* off, DTR down */
void ser_pause(void);           /* around a desk accessory: no interrupts, RTS down */
void ser_resume(void);
/* the switcher (asideVector, V91): as ser_pause; the main loop's
   ser_wake arms the port again and returns 1 when it did */
void ser_aside(void);
unsigned char ser_wake(void);
extern unsigned char ser_asleep;
unsigned char ser_msr(void);
/* up to max received bytes into buf (below $A000); the RAM bank kept */
unsigned int __fastcall__ ser_get(unsigned char *buf, unsigned int max);
/* a byte to send (waits while the ring is full) */
void __fastcall__ ser_byte(unsigned char c);
unsigned char ser_txroom(void);
/* 1: everything sent (the ring and the chip: LSR's TEMT) */
unsigned char ser_sent(void);

/* the modem's rate (vrsync.c; after Packet16, DECISIONS V94): Zimodem
   keeps the rate it was left at until it is powered off. "AT" at 115200,
   57600, 38400, 19200 and 9600 (0.5 s each) until "OK" or "ERROR"; at
   another rate than want, "ATB<want>" (the modem answers at the new
   rate) and the UART follows once the command has left the chip.
   x: the crystal (Hz / 1600), want: baud / 100. The caller reads the
   modem's lines and hands ser_sync_tick what it saw since the last call
   (0 nothing, 1 OK, 2 ERROR); each pass of its main loop. */
void __fastcall__ ser_sync(unsigned int x, unsigned int want);
/* 0 still looking; 1 the modem answered (at want now); 2 nothing
   answered (the UART at want) */
unsigned char __fastcall__ ser_sync_tick(unsigned char reply);
extern unsigned char ser_sync_new;      /* set at each new try: start the line reader afresh */
extern unsigned int ser_sync_found;     /* the rate that answered (/ 100), 0 none */

#endif
