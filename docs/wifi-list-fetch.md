# Veranda Dev: LIST, FETCH, DEL and RMDIR (files on the whole SD card)

Written 2026-12-13 CST. Veranda Dev (apps/dev, branch wifi) lists any folder of the X16's card and sends any file of it to the
laptop. The laptop's clients are tools/wifi/x16push.py (--list, --get) and Project X16's Remote X16 (C#). The
protocol is the one of docs/wifi-phase3-notes.md (lines ending in LF, after AUTH); this adds four commands: LIST and FETCH (read anywhere on the card), DEL and RMDIR (delete, anywhere on the card).

**Reach.** LIST and FETCH reach anything on the card, any absolute path from its root (/, /VERANDA/APPS, /DEV/SNAKE/SNAKE.PRG).
PUT keeps its confinement to /DEV/<project>/ (Robert, 2026-12-13: for now). INSTALL keeps its own rules (.cvt under VERANDA/).
DEL and RMDIR reach anywhere on the card too (Robert, 2026-12-13), except that "/" and "/DEV" themselves are never removed (any letter case:
the card's DOS ignores it). One check in Dev (del_ok in apps/dev/main.c) decides it, so confining them again is a one-line change.

## The greeting

    VDEV1 last=<project> result=<0|1> sub=1 pull=1 del=1 q=1

pull=1: this Dev has LIST and FETCH. del=1: it has DEL and RMDIR. q=1: a waiting client is told `BUSY <pos> <n>`, and the active session may use `SESS LIST` and `DROP`. A Dev without them answers ERR what? to those commands.

## The path

The rest of the line after the command and one or more spaces (trailing spaces are dropped; a name may hold spaces: no escapes).
The whole line is 99 bytes at most, so a path is at most 90 or so.

- absolute: it starts with "/"; "/" is the card's root; "/" separates names; no other separator.
- every name is 1 or more bytes and not only dots: no empty name ("//"), no "." and no "..", no trailing "/" (except the root).
- no control byte (below 32, or 127) and none of  \ : * ? " = , @ $  (DOS wildcards and command letters).
- anything else is ERR (a message), and the session goes on. A path that is not absolute is refused: Dev takes exactly the form Project X16\nsends. (x16push turns a relative name such as ROCKRUN/LEVEL1.DAT into /DEV/ROCKRUN/LEVEL1.DAT on its own side, before it sends.)

## LIST <path>

Answers a folder's entries in the card's order (not sorted), one line each, then END:

    D - <name>               a folder
    F <size> <name>          a file; <size> is its size in bytes, decimal
    END
    | ERR <why>              (a bad path: "path: ..."; "no such folder"; "the folder could not be read")

<name> is the rest of the line (it may hold spaces; it has no control byte; names over 62 bytes and "." / ".." are left out; hidden
names such as .SYSTEM are listed). Lines come as the card is read, so a big folder is long in coming; a WAIT <n> line may come
between them: ignore it. A client that wants folders first sorts them itself.

## FETCH <path>

Answers a file, size and CRC-32 first, so the file is read twice: once to the end for its CRC-32 (this is the same slow check PUT
makes: a WAIT <bytes read so far> line every 4 KB meanwhile, nothing else), then again as the bytes go out:

    WAIT <bytes>             (0 or more, before DATA only; ignore)
    DATA <size> <crc32>      size in bytes (decimal), crc32 8 lowercase hex digits (IEEE CRC-32, as PUT's, zlib.crc32)
    <size> bytes             exactly, no line end after them
    | ERR <why>              ("a folder: use LIST"; "no such file"; "path: ..."); nothing else follows

The laptop reads <size> bytes, computes the CRC-32 and compares. If the X16 cannot read the card part-way it stops sending and hangs
up (ATH): the laptop sees the connection close before <size> bytes and treats the transfer as failed. An empty file is
"DATA 0 00000000" and no bytes. Files of any size the card holds (the size is a 32-bit number).

While a LIST or FETCH is going out the laptop sends nothing; a line that comes meanwhile ends the session (a client waits for END or the last byte before it sends anything). Afterwards the
session goes on: any command, then BYE.

## DEL <path> and RMDIR <path>

The path is as for LIST and FETCH (absolute, "/" separators, no "." or ".."; the same refusals). The answer is one line:

    OK
    | ERR <why>

- DEL deletes a file. A folder: ERR a folder: use RMDIR. A file that is not there: ERR no such file.
- RMDIR removes a folder that has nothing in it. A folder with anything inside: ERR the folder is not empty (or could not be removed); nothing is deleted
  (the card's DOS refuses; Dev never deletes inside a folder). Not a folder or not there: ERR no such folder.
- Scope: any path on the card (a file in a game's folder, in /VERANDA, in the root), except "/" and "/DEV" itself (any letter case):
  ERR not allowed: / and /DEV stay. The session goes on after every ERR. A wrong path: ERR path: /<folder>/<name> from the card's root.
- There is no undo and no recursion: a laptop that wants a folder gone walks it with LIST, sends DEL for each file and RMDIR for each folder, deepest first.
- A DEL or RMDIR sent while a LIST or FETCH is going out ends the session, as every command does.

## Differences from Project X16's proposed spec (docs/remote-x16.md)

1. LIST is in the card's order, not "folders first, then by name": the client sorts (a 1 KB or 2 KB sort is cheap there, and Dev has no room for it).
2. A WAIT <n> line may come before DATA (FETCH, the CRC-32 pass) and between LIST lines: the client skips lines starting with WAIT.
   The proposal had no such line; without it a big FETCH would be silent for tens of seconds and a client's read timeout would fire.
3. Names over 62 bytes, "." and ".." are left out of LIST; a name with a control byte too.
4. The bad-name list is longer than "bad name": a path with one of  \ : * ? " = , @ $  or a control byte is refused (ERR path: ...).
5. Dev sends the bytes without an ACK from the laptop (the proposal's first choice); the modem's packet mode paces them. No ACK <n> is needed.
6. A wrong command still answers ERR what? (AUTH PUT INSTALL RUN GET LIST FETCH DEL RMDIR STAT SESS SHOT RESTART DROP BYE). Dev still serves one authenticated session at a time; further connections wait in a queue of two (`q=1`, `BUSY <pos> <n>`). A LIST or FETCH sent while another is still going out ends the session.

7. DEL and RMDIR are not in the proposal (added 2026-12-13 at Robert's request); see above.

Everything else is as proposed: pull=1, "D - name", "F size name", END, "DATA size crc32", the path form, FETCH named FETCH, no size limit.

## Errors and limits

- ERR lines do not end the session. A wrong token does (as before). One authenticated session runs at a time; two more connections may wait (`BUSY 1 1` / `BUSY 2 2`) and a fourth is refused with `BUSY 0 2` and hung up.
- A session that sends nothing for 90 seconds is dropped by Dev (see below), also when a packet's bytes stopped short.
- The listing is open on the card while it goes out, and the file too; nothing else is done meanwhile.

## For a C# client

1. Connect, skip any leading `BUSY <pos> <n>` lines, read the greeting, check it starts with VDEV1 and has pull=1; send AUTH <token>, read OK. `BUSY 0 2` means the queue is full.
2. LIST: send "LIST " + path + "\n"; read lines until "END" or a line starting with ERR; skip lines starting with "WAIT".
   A line "D - name": folder; "F size name": split the line at the first two spaces after the letter (name keeps its spaces).
3. FETCH: send "FETCH " + path + "\n"; read lines; skip "WAIT ..."; "DATA size crc" then read exactly size bytes from the same
   stream (the line reader must hand over what it has buffered past the LF); compare System.IO.Hashing.Crc32 (reflected,
   init and final xor 0xFFFFFFFF) with crc; "ERR ..." is the refusal. Set the read timeout to 30 s or more: the CRC-32 pass of a big file takes
   a few seconds per 100 KB before the first byte (WAIT lines come meanwhile) and the real card is slower than the emulator.
4. Send BYE, read "OK bye".

Tested in x16emu with tools/wifi/listsmoke.sh (see docs/wifi-phase3-notes.md section 6).

