#!/usr/bin/env python3
"""Host tests for x16push BUSY handling and the q=1 line formats.

These do not need the X16: a local TCP server plays Veranda Dev.
The emulator smoke (devsmoke.sh) covers the real firmware path.
"""
import os
import socket
import sys
import threading
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import x16push


def serve(handler):
    s = socket.socket()
    s.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
    s.bind(("127.0.0.1", 0))
    s.listen(4)
    port = s.getsockname()[1]

    def run():
        while True:
            try:
                c, _ = s.accept()
            except OSError:
                break
            threading.Thread(target=handler, args=(c,), daemon=True).start()

    threading.Thread(target=run, daemon=True).start()
    return s, port


def fail(msg):
    print("q1test: FAIL", msg)
    return 1


def main():
    nfail = 0

    def greet_busy(c):
        with c:
            c.sendall(b"BUSY 1 1\nVDEV1 last=- result=0 sub=1 pull=1 del=1 q=1\n")
            time.sleep(0.2)

    srv, port = serve(greet_busy)
    g = x16push.greeting("127.0.0.1", port, 2.0)
    srv.close()
    if not g or not g.startswith("VDEV1") or "q=1" not in g:
        nfail += fail("greeting skipped BUSY: %r" % g)

    def greet_full(c):
        with c:
            c.sendall(b"BUSY 0 2\n")
            time.sleep(0.2)

    srv, port = serve(greet_full)
    g = x16push.greeting("127.0.0.1", port, 1.0)
    srv.close()
    if g is not None:
        nfail += fail("BUSY 0 2 treated as a greeting: %r" % g)

    def sess(c):
        with c:
            f = c.makefile("rwb", buffering=0)
            c.sendall(b"BUSY 1 1\nVDEV1 last=snake result=1 sub=1 pull=1 del=1 q=1\n")
            while True:
                line = f.readline()
                if not line:
                    break
                line = line.decode("latin-1").strip()
                if line.startswith("AUTH "):
                    c.sendall(b"OK\n")
                elif line == "SESS LIST":
                    c.sendall(b"S 0 active 7 127.0.0.1 1 3 idle\nS 1 queued 8 - 0 - wait\nEND\n")
                elif line == "DROP 1":
                    c.sendall(b"OK dropped 1\n")
                elif line in ("DROP SELF", "BYE"):
                    c.sendall(b"OK bye\n")
                    break

    srv, port = serve(sess)
    k, hello = x16push.connect("127.0.0.1", port, "TOK", quiet=True, tries=1)
    if hello.get("q") != "1":
        nfail += fail("connect hello %r" % hello)
    k.send("SESS LIST")
    lines = [k.line(), k.line(), k.line()]
    if lines != ["S 0 active 7 127.0.0.1 1 3 idle", "S 1 queued 8 - 0 - wait", "END"]:
        nfail += fail("SESS LIST %r" % lines)
    if k.ask("DROP 1") != "OK dropped 1":
        nfail += fail("DROP 1")
    if k.ask("DROP SELF") != "OK bye":
        nfail += fail("DROP SELF")
    k.close()
    srv.close()

    if nfail:
        print("q1test: FAIL", nfail)
        return 1
    print("q1test: PASS")
    return 0


if __name__ == "__main__":
    sys.exit(main())
