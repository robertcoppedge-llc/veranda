# How to push your X16 build to the real board (for project agents)

Robert's X16 runs Veranda Dev (Veranda > Internet) while he wants pushes. It shows the X16's address, port and token.

    D:\Vintage\src\veranda-x16\tools\wifi\x16push.cmd build\GAME.PRG --run --fetch-result

- The PRG must load at $0801 and be at most 38,657 bytes; bigger pushes are refused. Larger games need a loader PRG under that size plus data files (push the project folder; see docs/open-notes.md, "Veranda Dev's one-file limit").
- The program must quit back to BASIC (the quit standard), not reset, and stay out of Veranda's RAM banks. Then Veranda and Veranda Dev come back on their own.
- To report results, write RESULT.TXT next to the PRG (current folder, "result.txt,s,w" with cc65's charmap); --fetch-result brings it back to results\<project>\RESULT.TXT.
- Push only when Robert has Veranda Dev open and has asked for it; the X16 never pulls.
- Not yet added to the project repos: this is the follow-up.
- No address needed: x16push finds Veranda Dev on the laptop's network and keeps the address and the token. `x16push --find` prints it. If it cannot find it, Veranda Dev is not open. A waiting connection may see `BUSY <pos> <n>` before the `VDEV1` greeting (`q=1`); x16push skips those lines. `BUSY 0 2` means the queue is full.
- A folder is pushed whole, with its subfolders: x16push D:\path\ROCKRUN puts CAVES\X.BD at /DEV/ROCKRUN/CAVES/X.BD (Veranda Dev makes the folders). Names must be 1 to 16 of A-Z a-z 0-9 - _ . (not starting with a dot), at most 3 folders deep; a file with another name (a space, a longer name) stops the push before anything is sent and is listed (--skip-invalid pushes the rest). --project ROCKRUN/HISCORES sends the files into that subfolder. This needs the Veranda Dev that says sub=1 in its greeting (x16push says so if not).
- Big files are fine: Veranda Dev checks each file on the card by CRC-32 and says WAIT meanwhile (a 114 KB file takes about a minute and a half; do not stop it).
- Installing a program (.cvt) on the X16 without Veranda Update: `x16push --install "Name.cvt" [--to VERANDA/APPS/Games]`.
- Looking at the card and fetching from it: `x16push --list /VERANDA/APPS`, `x16push --get /DEV/ROCKRUN/HISCORES/SCORES.DAT scores.dat`, `x16push -r --get /DEV/ROCKRUN rockrun` (any folder or file of the card, not only /DEV; needs pull=1 in the greeting; docs/wifi-list-fetch.md). PUT is still only into /DEV/<project>/.
- Deleting on the card: `x16push --del /DEV/ROCKRUN/OLD.DAT`, `x16push --rmdir /DEV/ROCKRUN/OLDFOLDER` (an empty folder only; several paths may follow each option; any path on the card except / and /DEV themselves; needs del=1 in the greeting). No undo.
