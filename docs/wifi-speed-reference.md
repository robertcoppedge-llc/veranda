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

## Results

| Phase | 57600 | 115200 | 230400 | 460800 | 921600 | After the run |
| --- | --- | --- | --- | --- | --- | --- |
| Packet write, first send | 33.27 s, 1,970 B/s, card CRC matched | STAT said `baud=115200`, then the X16 closed the connection at 8.78 s. STAT afterward: `baud=57600` | not tried | not tried | not tried | The failed send deleted the file. The script's fetch then got `ERR no such file`. |
| Packet write, restore | 33.2 s, 1,976 B/s, card CRC matched. Fetch of all 65,536 bytes matched the laptop copy | | | | | Link left at 57600 |
| Bank hold, first send | 33.17 s, 1,975 B/s, card CRC matched | STAT said `baud=115200`, then the X16 closed the connection at 3.81 s. STAT afterward: `baud=57600` | not tried | not tried | not tried | The failed send deleted the file. The script's fetch then got `ERR no such file`. |
| Bank hold, restore | 33.4 s, 1,963 B/s, card CRC matched | | | | | Link left at 57600. File is `/DEV/CONTROL/CTRL64K.BIN` again |

57600 on the packet-write path is about a third of the 5,760 B/s the wire can carry. The bank-hold samples at 57600 (1,975 and 1,963 B/s) sit in that same band. 115200 still closed the link, this time at 3.81 s, and Dev stepped back to 57600, so the faster rungs were not tried. At about 2,000 B/s, 3.81 s is roughly the first 8 KB. A 32 KB hold would not have been written yet. An 8 KB hold (one bank) would be flushing right then.

## Other files, not rows on this sheet

These used the packet-write path. They are here so they are not pasted in as control-file numbers.

- Star Trek tree, 16 Dec 2026, about 10:37–11:12 AM CT: 383 files, 3,311,313 bytes, 57600 only, 35 min 20 s. Every PUT CRC-checked. Three files were fetched back and matched byte for byte. Two names dropped once and succeeded on retry, still at 57600.
- 12 Dec 2026, a 114,590-byte file (TETRADS-size, not `CTRL64K.BIN`): about 60 s once Dev wrote a packet per `FWrite` and read the card back in slices. The older byte-at-a-time write was about 85 s in the emulator.

## Adding a row

Install the Dev under test, send `CTRL64K.BIN` at 57600 first, and only then the next rung. Record seconds, bytes/s, whether the card CRC matched, and the baud STAT showed after a failure. Leave the link on a rate that finished.
