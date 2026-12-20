#!/usr/bin/env python3
"""Symbol files of the debug build (tools/build-debug.sh).

usage: mklbl.py <ld65 .map file> <out.lbl>

Writes the exports of an ld65 map file ("Exports list by name") as a VICE
label file, the format the kernel's build already writes with ld65 -Ln
(.lab files, which x16emu's monitor reads with "ll"):
    al 008013 .main
"""
import re
import sys


def main():
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    src, dst = sys.argv[1:]
    lines = open(src, encoding='latin-1').read().splitlines()
    syms = []
    inside = False
    for line in lines:
        if line.startswith('Exports list by name'):
            inside = True
            continue
        if inside and (line.startswith('Exports list by value') or line.startswith('Imports list')):
            break
        if not inside or line.startswith('---'):
            continue
        for m in re.finditer(r'(\S+)\s+([0-9A-Fa-f]{6})\s+[A-Z]{3}', line):
            syms.append((int(m.group(2), 16), m.group(1)))
    with open(dst, 'w', newline='\n') as f:
        for addr, name in sorted(syms):
            f.write('al %06X .%s\n' % (addr, name))
    print('%s: %d labels' % (dst, len(syms)))


if __name__ == '__main__':
    main()
