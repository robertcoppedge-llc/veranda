# Control-file speed reference

16 Dec 2026, America/Chicago. This is the sheet later runs add a row to. Same file every time, so a faster or slower number is the transfer, not a different payload.

The bank-hold Dev (pull request #11, squash commit `dd74eff`) was installed at about 12:12 PM CT on 16 Dec 2026: `VERANDA/APPS/Internet/Veranda Dev.cvt`, 36,637 bytes, CRC-32 `4c4a674f`. The control file was sent again right after that.

## The file

Use this file for every row below. Do not swap in Star Trek or another build and call it the same test.

| | |
| --- | --- |
| Name | `CTRL64K.BIN` |
| Bytes | 65,536 |
| CRC-32 | `0b073b6e` |
| Layout | Text `X16CTRL 65536 v1`, then byte `i` is `i` mod 256 |
| Card path | `/DEV/CONTROL/CTRL64K.BIN` |
| Host | `192.168.4.59` port `6464` |

Time is from the PUT through the `OK` CRC line. That includes the card reading the file back. Rate is 65,536 divided by that time. An 8N1 line carries baud/10 bytes per second: 5,760 at 57600, 11,520 at 115200, 23,040 at 230400, 46,080 at 460800, 92,160 at 921600.

## Approaches

| Phase | What the X16 did | On the board with this file |
| --- | --- | --- |
| Packet write | Each received slice is `FWrite`n as it arrives. ACK every 1,024 bytes. 115200 uses the same 30-step poll as 57600 (`ser_fast` 1). A short packet above 57600 steps one baud rung down. Link ends at `$85FF`. Installed Dev CRC-32 `576e1434`. | Yes. 16 Dec 2026, about 11:30 AM CT. |
| Bank hold | Up to 4 RAM banks (32 KB; else 16 KB, else 8 KB). ACK while the next 1,024-byte chunk still fits. When it would not, or the file ends, the banks are written, then ACK. 115200 uses the 15-step poll (`ser_fast` 2), the same grid as 230400. Read-back CRC-32 unchanged. Link ends at `$85DA`. Commit `dd74eff`. Installed CRC-32 `4c4a674f`. | Yes. 16 Dec 2026, about 12:13 PM CT. |
| One XON ahead | Same hold as the row above. While a PUT is open and this packet will not finish the chunk, the file, or the hold, the next XON goes out when the header arrives. Commit `abf6fcf`. Installed CRC-32 `c5488739`. Link ends at `$85BA`. | Yes. 16 Dec 2026, about 12:45 PM CT. 57600 only. |
| UART receive interrupt | Same receive path. `ser_open` asks for IER `0x05` (received data and line status), as Term does with I on. The VERA line poll stays. Commit `64379d9`. Installed CRC-32 `ceb826cc`. Link still ends at `$85BA`. | Yes. 16 Dec 2026, about 1:06 PM CT. 57600, 115200, then 230400. |
| Receive pump | Same interrupt and one XON ahead. During a PUT, Dev keeps reading the UART instead of returning to the kernel, so the next XON goes out while this packet's payload is still arriving. The rate line is not drawn during the PUT. Transmit buffer 940 bytes. Link ends at `$85E6`. Commit `91a74ac`. Installed CRC-32 `f4f0da42`. | Yes. 16 Dec 2026, about 1:36 PM CT. 57600 and 115200. The 230400 step did not come back. |
| XON burst | Same pump. While a PUT is open, Dev asks for up to four packets at once (this one plus three XONs, about 1 KB), and only for bytes still inside the current 1,024-byte chunk. The card write still waits until nothing is in flight. Transmit buffer 620 bytes. Link ends at `$85D1`. Commit `55048bf`. Installed CRC-32 `25364de9`. | Yes. 16 Dec 2026, about 2:19 PM CT. 57600, then 115200. No step to 230400. |
| Raw body | The modem was set to `ATF0` before it was told to listen. Transmit buffer 524 bytes. Link ends at `$85ED`. Commit `e346e0e`. Installed CRC-32 `36180159`. `ATF0` on this Zimodem is RTS/CTS. The listener was restored after this (`c0a4472`). | Installed about 2:27 PM CT. It did not stay up. No control-file time. |
| Flow off | The listener stays `ATF3`. After a PUT's GO has been answered, Dev sends `AT&K0` (flow control off, packet flag left set) so packets follow with no XON, then `ATF3` again before the card read-back. Transmit buffer 420 bytes. Link ends at `$85D7`. Overlay 1 still ends at `$BFF6`. Installed CRC-32 `89295795`. | Yes. 16 Dec 2026, about 4:51 PM CT. 57600, then 115200. No step to 230400. |
| No card (SINK) | `SINK <size> <crc32>`. Same 1,024-byte ACKs and the same `AT&K0` then `ATF3` as flow-off. The bytes are CRC'd in memory. No directory, no file, no read-back. The on-screen log is 3 lines so this code fits in the overlay bank. Transmit buffer 296 bytes. Link ends at `$85F1`. Overlay 1 ends at `$BFF4`. Installed 37,907 bytes, CRC-32 `a4c3dbbb`. | Yes. 16 Dec 2026, about 5:16 PM CT. 57600, then 115200. No step to 230400. |

## Results

| Phase | 57600 | 115200 | 230400 | 460800 | 921600 | After the run |
| --- | --- | --- | --- | --- | --- | --- |
| Packet write, first send | 33.27 s, 1,970 B/s, card CRC matched | STAT said `baud=115200`, then the X16 closed the connection at 8.78 s. STAT afterward: `baud=57600` | not tried | not tried | not tried | The failed send deleted the file. The script's fetch then got `ERR no such file`. |
| Packet write, restore | 33.2 s, 1,976 B/s, card CRC matched. Fetch of all 65,536 bytes matched the laptop copy | | | | | Link left at 57600 |
| Bank hold, first send | 33.17 s, 1,975 B/s, card CRC matched | STAT said `baud=115200`, then the X16 closed the connection at 3.81 s. STAT afterward: `baud=57600` | not tried | not tried | not tried | The failed send deleted the file. The script's fetch then got `ERR no such file`. |
| Bank hold, restore | 33.4 s, 1,963 B/s, card CRC matched | | | | | Link left at 57600. File is `/DEV/CONTROL/CTRL64K.BIN` again |
| One XON ahead, first send | 30.9 s, 2,122 B/s, card CRC matched | not tried | not tried | not tried | not tried | STAT before the send: `baud=57600` |
| One XON ahead, second send | 30.9 s, 2,121 B/s, card CRC matched | | | | | Link left at 57600. File is `/DEV/CONTROL/CTRL64K.BIN` |
| UART interrupt, first send | 30.86 s, 2,123 B/s, card CRC matched | 25.81 s, 2,539 B/s, card CRC matched. STAT stayed `baud=115200` | the X16 closed the connection at 2.44 s. STAT afterward: `baud=115200` | not tried | not tried | The 230400 send deleted the file. |
| UART interrupt, restore | | 25.72 s, 2,548 B/s, card CRC matched | | | | Link left at 115200. File is `/DEV/CONTROL/CTRL64K.BIN` again |
| Receive pump | 30.7 s, 2,133 B/s, card CRC matched | 25.5 s, 2,573 B/s, card CRC matched. STAT stayed `baud=115200` | STEP toward 230400 did not answer again. Port 6464 accepts and closes with no bytes | not tried | not tried | Last STAT before that STEP: `baud=115200`. The file had just CRC-matched |
| XON burst | 30.5 s, 2,147 B/s, card CRC matched | 27.5 s, 2,384 B/s, card CRC matched. STAT stayed `baud=115200` | not tried | not tried | not tried | Link left at 115200. File is `/DEV/CONTROL/CTRL64K.BIN` |
| Raw body | no time. The listener did not stay up | no time | not tried | not tried | not tried | One `VDEV1`, then port 6464 accepts and closes with no bytes |
| XON burst, card restore | 31.21 s, 2,100 B/s, card CRC matched | 27.74 s, 2,362 B/s, card CRC matched. STAT stayed `baud=115200` | not tried | not tried | not tried | About 4:38 PM CT, after the cvt was copied onto the card. Fetch of all 65,536 bytes matched. Link left at 115200 |
| Flow off | 30.43 s, 2,153 B/s, card CRC matched | 25.36 s, 2,584 B/s, card CRC matched. STAT stayed `baud=115200` | not tried | not tried | not tried | About 4:51 PM CT. Fetch of all 65,536 bytes matched (23.6 s). Link left at 115200. File is `/DEV/CONTROL/CTRL64K.BIN` |
| No card (SINK) | 22.52 s, 2,910 B/s, memory CRC matched | 23.62 s, 2,775 B/s, memory CRC matched. STAT stayed `baud=115200` | not tried | not tried | not tried | About 5:16 PM CT. Nothing written, so no fetch. Link left at 115200 |

57600 on the packet-write path is about a third of the 5,760 B/s the wire can carry. The bank-hold samples at 57600 (1,975 and 1,963 B/s) sit in that same band. 115200 still closed the link, this time at 3.81 s, and Dev stepped back to 57600, so the faster rungs were not tried. At about 2,000 B/s, 3.81 s is roughly the first 8 KB. A 32 KB hold would not have been written yet. An 8 KB hold (one bank) would be flushing right then.

The two XON-ahead sends agree with each other: 30.9 s, about 2,120 B/s. That is about 2.3 s under the bank-hold sends, and still about a third of the 5,760 B/s the wire can carry. The turn-round the emulator hid (59 ms a packet down to 49 ms) did not show up as a line-rate transfer on this card.

## One XON ahead, what was tried (16 Dec 2026)

The bank hold did not move 57600. The receive path asks the modem for one packet, then waits until those bytes are in before it asks again. Zimodem is in `ATF3`: one XON, then at most 254 bytes (`ATS40=254`). A 254-byte packet is about 47 ms on the wire at 57600. This control file took about 128 ms a packet, which is the roughly 2,000 B/s on every row above. Veranda measured the same gap: an XON after each packet was 59 ms in the emulator, and sending the next XON when the header arrives brought that to 49 ms (`docs/NET.md`, `net_ahead_on()`).

This build does that inside Dev's own pull, and only while a PUT is open:

- The header has arrived, a file is being received, and the hold banks are in use.
- This packet will not finish the 1,024-byte chunk or the file, so the ACK and any card write stay in a gap with no packet coming.
- The hold still has room for this chunk and the next one.
- Nothing else is waiting to go out (no command, no ACK).

`net_ahead_on()` stays off. It was removed from Update, FTP, Gemini, and Gopher because a pause on the real card, with the next packet already coming, dropped those sessions.

Installed about 12:44 PM CT: `VERANDA/APPS/Internet/Veranda Dev.cvt`, 36,891 bytes, CRC-32 `c5488739`. Two sends of `CTRL64K.BIN` at 57600, both 30.9 s and both CRC-matched. 115200 was not tried.

## UART receive interrupt, what the board did (16 Dec 2026)

Installed about 1:05 PM CT: `VERANDA/APPS/Internet/Veranda Dev.cvt`, 36,891 bytes, CRC-32 `ceb826cc`. `ser_open` asks for IER `0x05`. The link still ends at `$85BA`. Local check was the link and the pack check. The emulator smoke was not run.

57600 was 30.86 s, 2,123 B/s, the same band as the XON-ahead sends. The interrupt did not move that rung. 115200 finished for the first time: 25.81 s, 2,539 B/s, card CRC matched, and STAT stayed at 115200. A second send at 115200, restoring the file after the next rung failed, was 25.72 s, 2,548 B/s. That is about 400 B/s above 57600, and about a fifth of the 11,520 B/s the wire can carry. 230400 closed the connection at 2.44 s and Dev stepped back to 115200. 460800 and 921600 were not tried. The link was left at 115200, with `/DEV/CONTROL/CTRL64K.BIN` on the card.

The 57600 gap is still the packet turn-around, the ACK every 1,024 bytes, and the card read-back. Kevin's shared card-status interrupt is a different pin and stays open.

## Receive pump, what the board did (16 Dec 2026)

Installed about 1:35 PM CT: `VERANDA/APPS/Internet/Veranda Dev.cvt`, 37,145 bytes, CRC-32 `f4f0da42`. Link ends at `$85E6`. Local check was the link and the pack check. The emulator smoke was not run.

57600 was 30.7 s, 2,133 B/s. 115200 was 25.5 s, 2,573 B/s. Both matched the card CRC. Those sit on the UART-interrupt samples (30.86 s and 25.8 s). Staying in the receive loop did not move the file. The gap is not the tour of the kernel between packets.

The next STEP, toward 230400, did not come back. For the minute after it, and again after that, TCP to port 6464 connects and closes with no bytes, so there is no STAT and no restored file from here. The last STAT before that STEP was `baud=115200`, and the control file had just been checked. A reset of the X16 is what brings Dev back to the modem. 460800 and 921600 were not tried.

## XON burst (16 Dec 2026)

The control file is 258 modem packets. The time above the wire is about 19 s at both 57600 and 115200, about 75 ms a packet, and it barely moved when the XON went out earlier or the receive loop stayed on the UART. Raising the baud only removed wire time (30.7 s down to 25.5 s, against 11.4 s and 5.7 s of payload on the wire). `ATS40` is already 254, the size these packets use. An ACK every 1,024 bytes and the card read-back are too few to be that 19 s.

Installed about 2:18 PM CT, after a reset and opening Veranda Dev: `VERANDA/APPS/Internet/Veranda Dev.cvt`, 37,399 bytes, CRC-32 `25364de9`. The link ends at `$85D1`. Local check was the link and the pack check. The emulator smoke was not run.

57600 was 30.5 s, 2,147 B/s. 115200 was 27.5 s, 2,384 B/s. Both matched the card CRC. STAT stayed at 115200. 230400 was not tried. The link was left at 115200, with `/DEV/CONTROL/CTRL64K.BIN` on the card.

57600 matches the receive-pump send (30.7 s). 115200 is about 2 s slower than that build's 25.5 s. Asking for four packets at once did not remove the 75 ms. The modem is not sending the burst back to back.

## Raw body, what the board did (16 Dec 2026)

Installed about 2:27 PM CT: `VERANDA/APPS/Internet/Veranda Dev.cvt`, 37,653 bytes, CRC-32 `36180159`. The link ends at `$85ED`. The desktop was asked to open it again. One greeting, `VDEV1`, came back once. After that, port 6464 accepts and closes with no bytes. There is no control-file time. 57600 and 115200 were not run.

`ATF0` was sent before the listen command. That is the step that took the modem out of the mode the listener was using. The file source is back to the XON-burst Dev, which was answering, so the next install can listen. A raw stream has to be turned on after the listen is up, not before it. A reset and opening Veranda Dev is what makes a greeting possible again. If the greeting is still missing, the Wi-Fi card needs a power cycle so the modem reboots, and then Veranda Dev is opened.

## Listener still down after a reopen (16 Dec 2026)

About 3:41 PM CT, Veranda Dev was closed and opened again. The card still has the raw-body file (37,653 bytes, CRC-32 `36180159`). The install of the XON-burst cvt connected and then waited 20 seconds with no reply, so the file was not sent. A follow-up connection was accepted and returned no bytes for 8 seconds. AUTH never completed, so this Dev cannot replace itself over Wi-Fi.

The replacement cvt is built at `apps/dev/Veranda Dev.cvt`: 37,399 bytes, CRC-32 `3b349e2c`, and it contains `ATF3`. It is not on the card. The card path is `VERANDA/APPS/Internet/Veranda Dev.cvt`. No control-file time.

About 4:01 PM CT the card was on this PC as `E:`. `VERANDA/APPS/Internet/Veranda Dev.cvt` was the raw-body file (37,653 bytes, CRC-32 `36180159`, `ATF0`). It was replaced with the local XON-burst cvt. A read-back from the card was 37,399 bytes, CRC-32 `3b349e2c`, `ATF3`. The previous file is `C:\Users\rober\AppData\Local\Temp\Veranda-Dev-raw-36180159.cvt`. Eject then removed `E:`. The card still has to go back into the X16 before a greeting can be checked.

## Card restore of the XON burst (16 Dec 2026)

About 4:38 PM CT, after the card was back in the X16 and Veranda Dev was open. STAT was `baud=57600`. `CTRL64K.BIN` (65,536 bytes, CRC-32 `0b073b6e`) was sent twice.

57600 was 31.21 s, 2,100 B/s, card CRC matched. One STEP then left the link at 115200. 115200 was 27.74 s, 2,362 B/s, card CRC matched. A fetch of all 65,536 bytes matched the laptop copy (25.8 s). STAT afterward stayed `baud=115200`. 230400 was not tried. The link was left at 115200, with `/DEV/CONTROL/CTRL64K.BIN` on the card.

These sit on the earlier XON-burst samples (30.5 s and 27.5 s). The card copy of that build listens and finishes both rungs.

## Packets with flow control off (16 Dec 2026)

`ATF0` on this Zimodem is RTS/CTS. The listener stays `ATF3`. After a PUT's GO has been answered, Dev sends `AT&K0` so packets follow with no XON, then `ATF3` again before the card read-back. The transmit buffer is 420 bytes. The link ends at `$85D7`. Overlay 1 still ends at `$BFF6`.

Installed over Wi-Fi about 4:51 PM CT, then Dev opened again: `VERANDA/APPS/Internet/Veranda Dev.cvt`, 37,653 bytes, CRC-32 `89295795`. STAT was `baud=57600`. `CTRL64K.BIN` (65,536 bytes, CRC-32 `0b073b6e`) was sent twice.

57600 was 30.43 s, 2,153 B/s, card CRC matched. One STEP then left the link at 115200. 115200 was 25.36 s, 2,584 B/s, card CRC matched. A fetch of all 65,536 bytes matched the laptop copy (23.6 s). STAT afterward stayed `baud=115200`. 230400 was not tried. The link was left at 115200, with `/DEV/CONTROL/CTRL64K.BIN` on the card.

These sit on the receive-pump samples (30.7 s and 25.5 s). 115200 is about 2 s faster than the XON-burst card restore (27.74 s). The 75 ms a packet is still there.

## Card left out (16 Dec 2026)

`SINK` takes a size and a CRC-32, answers GO, and takes the same packets and 1,024-byte ACKs as PUT. After GO it still sends `AT&K0`, and `ATF3` is queued again before `OK`. The running CRC-32 is of the bytes as they arrived. Nothing is created on the card and nothing is read back. The laptop times `SINK` through `OK`. The control file's CRC-32 `0b073b6e` matched in memory at both rates.

The code sits in overlay 1. The on-screen log is 3 lines so the overlay bank still ends at `$BFF4` (11 bytes under `$BFFF`). The transmit buffer is 296 bytes. Main RAM ends at `$85F1` (14 bytes under the stack at `$8600`).

Installed over Wi-Fi about 5:16 PM CT, then Dev opened again: `VERANDA/APPS/Internet/Veranda Dev.cvt`, 37,907 bytes, CRC-32 `a4c3dbbb`. STAT was `baud=57600`.

57600 was 22.52 s, 2,910 B/s. One STEP then left the link at 115200. 115200 was 23.62 s, 2,775 B/s. 230400 was not tried. The link was left at 115200. PUT is unchanged, so a real file still writes the card.

Set next to the flow-off times (30.43 s and 25.36 s), the card was about 8 s of the 57600 PUT and about 1.7 s of the 115200 PUT. With that work gone, 115200 was slower than 57600. The wire at 57600 is about 11 s, so about 11 s of the 22.52 s is the packet loop. The wire at 115200 is about 6 s, and the same loop still fills the other 18 s. Doubling the baud did not shorten the transfer once the card was out of it.

## Writing while the next bytes arrive (16 Dec 2026, evening)

The hold already caches up to 32 KB and writes that cache before the ACK, so the laptop waits out the card. Writing that cache while the next bytes arrive would hide the card time behind the receive. The `SINK` times are the floor for that idea: 22.52 s at 57600 and 23.62 s at 115200. The card's share of a stored PUT is about 8 s at 57600 and about 1.7 s at 115200, and that share is the writes plus the read-back together. Overlap can cover the writes. The read-back still sits at the end of the file unless the next file's receive covers it. A perfect overlap lands on the `SINK` times.

There is one CPU. `FWrite` can run while the next packet is in flight when the UART interrupt keeps taking bytes. The 16C550 holds 16 bytes. A card stall with the next packet already coming has dropped sessions on this board, which is why an early XON was taken out of Update, FTP, Gemini, and Gopher. At 115200 there is about 1.7 s to hide. At 57600 there is about 8 s, and the result still meets the 22.5 s floor.

## What finished, and what was fastest (16 Dec 2026)

Flow off is the fastest run that stored the file and stayed up. 57600 was 30.43 s, 2,153 B/s. 115200 was 25.36 s, 2,584 B/s. Both matched the card CRC. A fetch of all 65,536 bytes matched. The link stayed at 115200.

`SINK` was faster, 22.52 s and 23.62 s, and the memory CRC matched. It stores nothing. The receive pump stored the file at 30.7 s and 25.5 s, and both rates finished. The packet write and the bank hold finished at 57600, and 115200 closed the link. The raw `ATF0` build greeted once and then the listener died.

## The laptop is already on TCP (16 Dec 2026)

`x16push` opens a TCP connection to port 6464. Zimodem answers it and reads the socket. That read is the acknowledgement the laptop's TCP stack retires. The X16 then sees UART packets, `[ id size crc8 ]` and up to 254 bytes, one packet each pass of `sendNextPacket`. A byte lost on that UART has already been retired by the laptop. The laptop's TCP has nothing left to send again.

Zimodem keeps the last few packets. `ATL` sends one of them again (`reSendLastPacket`). Dev does not send `ATL`. A CRC-8 miss, or a packet that comes up short, hangs the session up. The partial file is deleted, and `x16push` sends the whole file again, three tries. On the Star Trek tree, two names failed once and the retry worked. That is a whole-file restart. `ATL` for the packet the modem still holds would finish a bad packet in place. The window is a few packets. The control-file runs that finished did not lose one. They paid one modem loop per packet. A resend lets a damaged run complete. The 22 s stays where it is.

A TCP stack on the X16 would make the 6502 the endpoint, so its ACK would be the one that retires the bytes. The ESP would bridge IP, PPP or SLIP or the same idea, instead of terminating the socket the way Zimodem does now. The stack has to fit beside a link that already ends at `$85F1`. The bytes would still cross the same UART. That recovers a lost UART byte the way TCP does. The one-packet loop stays the speed ceiling unless the modem also stops framing a single 254-byte packet per pass. The smaller recovery already in reach is `ATL` for a bad packet, or a PUT that resumes from the last 1,024-byte ACK instead of deleting the file. `vrnet` already does the `ATL` path when a program calls `net_resend_on` (`sdk/lib/vrresend.s`, about 340 bytes). Veranda Ask uses it. Dev does not. It hangs the session up.

## Starting without Zimodem (16 Dec 2026, evening)

Zimodem is the program on the card's ESP32. It is not in the X16 ROM. The ROM build checked here (r49, `kernal.sym`) has the IEC disk bus (`serial_listn`, `serial_talk`, `serial_ciout`, `serial_acptr`) and I2C through `extapi`. It has no entry for the 16C550, no Wi-Fi, and no TCP. The TexElec card is an ESP32 behind that UART at `$9FE0`, crystal 14.7456 MHz. TCP and DNS run on the ESP32. Veranda's own driver, `vrser`, talks to the UART. `vrnet` talks to Zimodem.

A from-scratch transfer still needs a program on the ESP32, because the 6502 cannot join the network by itself. That program can be a pipe: it holds the TCP socket and writes a long framed stream to the UART, and it resends a span until the X16 accepts it. The X16 side is `vrser` plus a length and a CRC. That is the shape that can leave the one-packet loop behind. A TCP stack on the 6502 is the same idea with the endpoint moved, and the ROM does not contain one. Espressif's AT firmware is another program for the same ESP. It is command mode plus a transparent mode, the same shape as Zimodem, and it is not in the ROM either.

Reflashing the card replaces the firmware Term, Update, FTP, Gopher, Gemini, and the rest of Veranda already speak. A pipe used only while Dev is transferring, with Zimodem restored after, is the contained version of that start.

The SD card that came with the X16, copied at `D:\Vintage\x16-sd-original`, has one serial utility: `APPS\ROMTERM.PRG` (9,612 bytes, version 1.23, 2024). It is a terminal for the expansion UART. Its screen offers baud from 50 to 921600, echo, a port at `$9Fxx`, flow off or RTS/CTS or XON/XOFF, and ANSI, ASCII, or CBM. Nothing on that card contains telnet, Zimodem, or ESP32. `SYSTEM\ROM-UPDATE\ROM.BIN` is the factory ROM and has no terminal and no UART strings. ROMTERM can type at a modem that is already installed. It does not open a TCP connection of its own. A permanent replacement strands those programs.

## 115200, and asking for a bad packet again (16 Dec 2026, night)

Dev opens the link at 115200 (`ser_sync` asked for 1152). Flow off is unchanged: `AT&K0` after GO, `ATF3` before the read-back. A packet that fails its CRC-8, or that stops short during a PUT or a SINK while the receive ring is empty, is asked for again with `ATL`, up to three times. That command is a pull: the modem sends the packet, not `OK`. The file stays open. After three misses, or when later bytes are already waiting in the ring, the session drops and `x16push` sends the file again. PUT still writes the card and reads it back. The on-screen log is one line. Main RAM ends at `$85CC` (51 bytes under the stack). Overlay 1 ends at `$BFD3`. Copied onto the card about 10:18 PM CT, while the card was `E:`: `VERANDA/APPS/Internet/Veranda Dev.cvt`, 38,415 bytes, CRC-32 `0ac2b102`. The previous file (37,907 bytes, CRC-32 `a4c3dbbb`) is `C:\Users\rober\AppData\Local\Temp\Veranda-Dev-a4c3dbbb.cvt`. A read-back from the card matched. The card still has to go back into the X16 before a greeting or a saved file can be checked.

## Where this stands (16 Dec 2026, evening)

The Dev on the card is the SINK build: `VERANDA/APPS/Internet/Veranda Dev.cvt`, 37,907 bytes, CRC-32 `a4c3dbbb`. The link was left at 115200. Dev was answering. The on-screen log shows 3 lines. PUT still writes the card. `/DEV/CONTROL/CTRL64K.BIN` is the control file from the earlier flow-off run, CRC-32 `0b073b6e`.

The best full PUT times are still 30.43 s at 57600 and 25.36 s at 115200. A SINK of the same bytes, same ACKs, same `AT&K0`, was 22.52 s and 23.62 s. The card is the smaller slice. The packet loop is the Wi-Fi ceiling, and it is already about 22 s with no card write and no read-back.

A rewrite of Dev against this same command mode would keep that ceiling. 230400 is the wrong next rung. The payload there is about 2.8 s of wire, and that rung has already dropped the link twice (closed at 2.44 s on the UART-interrupt build; the receive-pump STEP never came back).

What can still move the time:

1. Transparent stream for the body only. After GO has been answered, `ATO` (or `ATD` with no number) switches the open connection out of packet mode. Dev counts raw bytes and escapes back to command mode once, at the end. The laptop has to send the body without an ACK every 1,024 bytes, because each `+++` spends the modem's guard pause. The hold is 32 KB, so a 64 KB file flushes the card once in the middle. If that write falls behind the UART, bytes drop. The control file contains `+` (byte `0x2B`); a continuous stream does not meet the guard silence around `+++`, which is what keeps those bytes from escaping the modem. The listener stays `ATF3`. `ATF0` stays unused: on this firmware it is RTS/CTS, and sending it before `ATA` is what took the listener down. This is the try that can move the 22 s. SINK already shows that 22 s is still there with the card gone.
2. Write the hold while the next bytes arrive. That can hide the card's share, about 8 s at 57600 and about 1.7 s at 115200, and a perfect overlap lands on the SINK times. The read-back still sits at the end of the file. The UART interrupt has to keep up during `FWrite`, and a card stall with the next packet already coming has dropped sessions here before.
3. A Zimodem change that sends more than one packet per loop pass, or drains the socket in one pass. `ATS40` is already 254, and 255 is the firmware's ceiling, so fewer packets is a firmware change too.
4. `ATL` when a packet's CRC-8 fails or the packet comes up short, or a PUT that resumes from the last 1,024-byte ACK. Zimodem still holds the last few packets. Dev hangs up instead. `vrnet`'s `net_resend_on` already sends `ATL`. This finishes a damaged run. It leaves the 22 s in place.
5. A small pipe on the ESP32 in place of Zimodem's one-packet loop, used for the transfer and then Zimodem again. The ROM has nothing to put in its place: IEC serial, I2C, and no UART driver and no TCP. The X16 side stays `vrser` and a frame. A permanent firmware change strands Term and the other `vrnet` programs.

Copies kept on this PC: the raw-body cvt at `C:\Users\rober\AppData\Local\Temp\Veranda-Dev-raw-36180159.cvt` (37,653 bytes, CRC-32 `36180159`), and the XON-burst cvt at `C:\Users\rober\AppData\Local\Temp\Veranda-Dev-burst-3b349e2c.cvt` (37,399 bytes, CRC-32 `3b349e2c`).

## Other files, not rows on this sheet

These used the packet-write path. They are here so they are not pasted in as control-file numbers.

- Star Trek tree, 16 Dec 2026, about 10:37–11:12 AM CT: 383 files, 3,311,313 bytes, 57600 only, 35 min 20 s. Every PUT CRC-checked. Three files were fetched back and matched byte for byte. Two names dropped once and succeeded on retry, still at 57600.
- 12 Dec 2026, a 114,590-byte file (TETRADS-size, not `CTRL64K.BIN`): about 60 s once Dev wrote a packet per `FWrite` and read the card back in slices. The older byte-at-a-time write was about 85 s in the emulator.

## Adding a row

Install the Dev under test, send `CTRL64K.BIN` at 57600 first, and only then the next rung. Record seconds, bytes/s, whether the card CRC matched, and the baud STAT showed after a failure. Leave the link on a rate that finished.
