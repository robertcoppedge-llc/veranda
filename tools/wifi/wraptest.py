#!/usr/bin/env python3
"""Host tests for <file>.PRG.WRAP (#VERANDA-WRAP 1).

The rules match Project-X16's VerandaWrapper and the Veranda shell parser
in shell/wrap.c: 7-bit ASCII, LF, 64 chars a line, 2048 bytes, sidecar
named <prg>.WRAP, PRG names up to 45 characters.
"""
import os
import sys
import tempfile

HEADER = "#VERANDA-WRAP 1"
MAX_BYTES = 2048
MAX_LINE = 64
MAX_PRG = 45


def wrap_path(prg_name):
    if len(prg_name) > MAX_PRG:
        return None
    if len(prg_name) + 5 > 50:
        return None
    return prg_name + ".WRAP"


def parse(data):
    if isinstance(data, str):
        data = data.encode("ascii", "replace")
    data = data[:MAX_BYTES]
    text = data.decode("latin-1").replace("\r\n", "\n").replace("\r", "\n")
    lines = text.split("\n")
    i = 0
    while i < len(lines) and lines[i].strip() == "":
        i += 1
    if i >= len(lines) or lines[i].strip() != HEADER:
        return None
    i += 1
    cfg = {"name": "", "mode": "fullscreen", "args": "", "icon": None, "small": None}
    seen = set()
    while i < len(lines):
        line = lines[i][:MAX_LINE].rstrip()
        if line == "" or line.startswith("#"):
            i += 1
            continue
        if line in ("[icon]", "[small]"):
            small = line == "[small]"
            dim = 16 if small else 32
            i += 1
            block = []
            bad = False
            while i < len(lines):
                bl = lines[i][:MAX_LINE]
                if bl.strip() == "" or bl.startswith("#"):
                    i += 1
                    continue
                if bl.startswith("[") or ("=" in bl and bl.split("=", 1)[0].isalpha() and bl.split("=", 1)[0].islower()):
                    break
                if len(bl) != dim or any(c not in ".Kabcdefghijklmno" for c in bl):
                    bad = True
                block.append(bl)
                i += 1
            key = "small" if small else "icon"
            if not bad and len(block) == dim and cfg[key] is None:
                cfg[key] = block
            continue
        if "=" in line:
            key, val = line.split("=", 1)
            if key not in seen and key == key.lower() and " " not in key:
                seen.add(key)
                if key == "name":
                    cfg["name"] = "".join(c for c in val if 32 <= ord(c) <= 126)[:24]
                elif key == "mode":
                    cfg["mode"] = "windowed" if val == "windowed" else "fullscreen"
                elif key == "args":
                    cfg["args"] = "".join(c for c in val if 32 <= ord(c) <= 126)[:32]
        i += 1
    return cfg


def fail(msg):
    print("wraptest: FAIL", msg)
    return 1


def main():
    nfail = 0
    if wrap_path("SNAKE.PRG") != "SNAKE.PRG.WRAP":
        nfail += fail("sidecar name")
    if wrap_path("A" * 45 + ".PRG") is not None:
        nfail += fail("PRG longer than 45")
    if wrap_path("A" * 41 + ".PRG") != ("A" * 41 + ".PRG.WRAP"):
        nfail += fail("45-char PRG")

    if parse("name=Snake\n") is not None:
        nfail += fail("missing header accepted")
    if parse("#VERANDA-WRAP 2\nname=X\n") is not None:
        nfail += fail("version 2 accepted")

    icon = [("." * 16) + ("K" * 8) + "abcdefgh"] * 32
    small = ["..KKabcdefghijkl"] * 16
    text = "\n".join([
        "",
        HEADER,
        "name=Snake X16",
        "name=Ignored",
        "mode=windowed",
        "args=--fast",
        "[icon]",
        *icon,
        "[small]",
        *small,
        "",
    ])
    cfg = parse(text)
    if not cfg or cfg["name"] != "Snake X16" or cfg["mode"] != "windowed" or cfg["args"] != "--fast":
        nfail += fail("keys %r" % cfg)
    if not cfg or not cfg["icon"] or len(cfg["icon"]) != 32 or not cfg["small"]:
        nfail += fail("icons %r" % cfg)

    bad = parse(HEADER + "\nname=Star Trek\nmode=windowed\n[icon]\nBAD\n")
    if not bad or bad["name"] != "Star Trek" or bad["mode"] != "windowed" or bad["icon"] is not None:
        nfail += fail("invalid icon should keep keys")

    long_name = parse(HEADER + "\nname=" + ("N" * 30) + "\n")
    if not long_name or long_name["name"] != "N" * 24:
        nfail += fail("name truncate")

    huge = HEADER + "\n" + ("# pad\n" * 400) + "name=Late\n"
    late = parse(huge)
    if late and late["name"] == "Late":
        nfail += fail("bytes past 2048 were read")

    crlf = parse(HEADER + "\r\nname=CRLF\r\n")
    if not crlf or crlf["name"] != "CRLF":
        nfail += fail("CRLF")

    with tempfile.TemporaryDirectory() as d:
        p = os.path.join(d, "GAME.PRG.WRAP")
        open(p, "w", encoding="ascii", newline="\n").write(HEADER + "\nname=Game\n")
        loaded = parse(open(p, "rb").read())
        if not loaded or loaded["name"] != "Game":
            nfail += fail("file load")

    if nfail:
        print("wraptest: FAIL", nfail)
        return 1
    print("wraptest: PASS")
    return 0


if __name__ == "__main__":
    sys.exit(main())
