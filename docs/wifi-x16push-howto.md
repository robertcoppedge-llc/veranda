# How to push your X16 build to the real board (for project agents)

Robert's X16 runs Veranda Dev (Veranda > Internet) while he wants pushes. It shows the X16's address, port and token.

    D:\Vintage\src\veranda-x16\tools\wifi\x16push.cmd <X16 address> build\GAME.PRG --run --fetch-result

- The PRG must load at $0801 and be at most 38,657 bytes; bigger pushes are refused. Larger games need a loader PRG under that size plus data files (push the project folder).
- The program must quit back to BASIC (the quit standard), not reset, and stay out of Veranda's RAM banks. Then Veranda and Veranda Dev come back on their own.
- To report results, write RESULT.TXT next to the PRG (current folder, "result.txt,s,w" with cc65's charmap); --fetch-result brings it back to results\<project>\RESULT.TXT.
- Push only when Robert has Veranda Dev open and has asked for it; the X16 never pulls.
- Not yet added to the project repos: this is the follow-up.
