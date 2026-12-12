#!/usr/bin/env python3
"""Compare a built Veranda package folder with a release zip, file by file (SHA-256).

    python tools/wifi/compare.py <built folder> <release zip> [--list] [--ignore-cvt-stamp]

Prints how many files are identical, different, only in the build, only in the zip.
Files that differ are listed (all of them with --list; else the first 40).
"""
import hashlib
import os
import sys
import zipfile


def sha(b):
    return hashlib.sha256(b).hexdigest()


def main():
    args = [a for a in sys.argv[1:] if not a.startswith('--')]
    if len(args) != 2:
        raise SystemExit(__doc__)
    folder, zpath = args
    built = {}
    for root, _, files in os.walk(folder):
        for f in files:
            p = os.path.join(root, f)
            rel = os.path.relpath(p, folder).replace(os.sep, '/')
            with open(p, 'rb') as fh:
                built[rel] = sha(fh.read())
    rel = {}
    with zipfile.ZipFile(zpath) as z:
        for n in z.namelist():
            if not n.endswith('/'):
                rel[n] = sha(z.read(n))
    same = sorted(k for k in built if k in rel and built[k] == rel[k])
    diff = sorted(k for k in built if k in rel and built[k] != rel[k])
    only_b = sorted(k for k in built if k not in rel)
    only_r = sorted(k for k in rel if k not in built)
    if '--ignore-cvt-stamp' in sys.argv:
        # a .cvt's header holds the time it was packed (tools/vpack.py: datetime.now(), bytes 23-27):
        # hash the files with those five bytes zeroed, so a rebuild can be compared with a release
        def masked(data):
            b = bytearray(data)
            b[23:28] = bytes(5)
            return sha(bytes(b))
        with zipfile.ZipFile(zpath) as z:
            for k in list(diff):
                if k.endswith('.cvt'):
                    with open(os.path.join(folder, k), 'rb') as fh:
                        mine = masked(fh.read())
                    if mine == masked(z.read(k)):
                        diff.remove(k)
                        same.append(k)
                        print('same but for the pack time stamp: ' + k) if '--list' in sys.argv else None
    print('identical: %d, different: %d, only in the build: %d, only in the release: %d' % (len(same), len(diff), len(only_b), len(only_r)))
    lim = None if '--list' in sys.argv else 40
    for title, lst in (('different', diff), ('only in the build', only_b), ('only in the release', only_r)):
        if lst:
            print('%s:' % title)
            for k in lst[:lim]:
                print('  ' + k)
            if lim and len(lst) > lim:
                print('  ... %d more' % (len(lst) - lim))
    return 0 if not diff else 1


if __name__ == '__main__':
    sys.exit(main())
