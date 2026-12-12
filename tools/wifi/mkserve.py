#!/usr/bin/env python3
"""The package Veranda Update pulls from the laptop (branch wifi): the 1.0.8 release, byte for byte,
plus Veranda Wi-Fi.

    tools/wifi/mkserve.py --zip veranda-1.0.8-sdcard.zip --cvt "Veranda Wi-Fi.cvt" --cvt "Veranda Dev.cvt" --out build/wifi-serve
                          [--build wifi-d5fcfdd] [--date YYYY-MM-DD]

Why not the package tools/wifi/build.sh makes: it lacks the programs from Veranda's sibling
repositories (Write, Calc, ...), so its UPDATE.LST would not carry them, and every .cvt in it differs
from the card's in the pack time stamp (tools/vpack.py), so Update would re-fetch all of them. This
starts from the release the card has: every file stays as it is, and the new UPDATE.LST is the
release's (tools/mkmanifest.py's own parse and render) with one more line, the Wi-Fi program's. The
pack, z and tag lines are left out (a release's GitHub asset; the PC source does not use them).
Then it checks, and stops with an error when it is not so:
  - every line of the release's manifest is in the new one, unchanged (nothing dropped),
  - the only new line is the Wi-Fi program's, and each file the manifest names is in the folder
    with the size and CRC-32 the manifest says (the optional "opt" programs are not in a main
    package: Update fetches them only for a card that has them).
Written 2026-12-12 for Robert Coppedge's wifi branch; uses Veranda's tools (MIT, Marcin Spoczynski)."""
import argparse
import datetime
import os
import shutil
import sys
import zipfile
import zlib

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, '..'))
import mkmanifest  # noqa: E402

APP_DIR = 'VERANDA/APPS/Internet/'      # each --cvt goes here under its own file name


def crc_of(data):
    return zlib.crc32(data) & 0xFFFFFFFF


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--zip', required=True)
    ap.add_argument('--cvt', required=True, action='append', help='a program to add (repeat for more)')
    ap.add_argument('--out', required=True)
    ap.add_argument('--build', default='wifi')
    ap.add_argument('--date', default=datetime.date.today().isoformat())
    ap.add_argument('--note', default='Veranda 1.0.8 plus Veranda Wi-Fi and Veranda Dev (Internet).')
    a = ap.parse_args()
    if os.path.isdir(a.out):
        shutil.rmtree(a.out)
    os.makedirs(a.out)
    with zipfile.ZipFile(a.zip) as z:
        z.extractall(a.out)
    mpath = os.path.join(a.out, 'VERANDA', 'UPDATE.LST')
    with open(mpath, 'rb') as f:
        old_raw = f.read()
    head, ents = mkmanifest.parse(old_raw.decode('latin-1'))
    news = []
    total = 0
    for cvt in a.cvt:
        app_path = APP_DIR + os.path.basename(cvt)
        if any(e['path'] == app_path for e in ents):
            sys.exit('mkserve: the release already lists ' + app_path)
        with open(cvt, 'rb') as f:
            data = f.read()
        total += len(data)
        dest = os.path.join(a.out, *app_path.split('/'))
        os.makedirs(os.path.dirname(dest), exist_ok=True)
        with open(dest, 'wb') as f:
            f.write(data)
        news.append({'size': len(data), 'crc': crc_of(data), 'kind': 'app', 'min': '-',
                     'asset': '%08x.bin' % crc_of(data), 'path': app_path})
    app_paths = [n['path'] for n in news]
    last = max(i for i, e in enumerate(ents) if not e.get('opt'))
    ents2 = ents[:last + 1] + news + ents[last + 1:]
    text = mkmanifest.render(a.build, a.date, ents2, [a.note], None, head.get('version'))
    with open(mpath, 'w', newline='\n') as f:
        f.write(text)
    # checks
    h2, e2 = mkmanifest.parse(text)
    key = lambda e: (e['path'], e['size'], e['crc'], e['kind'], e['min'], e['asset'], bool(e.get('opt')))
    k_old, k_new = [key(e) for e in ents], [key(e) for e in e2]
    dropped = [k for k in k_old if k not in k_new]
    added = [k for k in k_new if k not in k_old]
    if dropped:
        sys.exit('mkserve: the new manifest drops: %s' % dropped[:5])
    if sorted(k[0] for k in added) != sorted(app_paths):
        sys.exit('mkserve: unexpected new lines: %s' % added[:5])
    bad = 0
    nopt = 0
    for e in e2:
        if e.get('opt'):
            nopt += 1
            continue
        p = os.path.join(a.out, *e['path'].split('/'))
        try:
            with open(p, 'rb') as f:
                d = f.read()
        except OSError:
            d = None
        if d is None or len(d) != e['size'] or crc_of(d) != e['crc']:
            print('mkserve: not as the manifest says: ' + e['path'])
            bad += 1
    if bad:
        sys.exit(1)
    print('mkserve: %s: build %s %s, %d files (%d of the release + %d programs, %d bytes), %d optional lines kept'
          % (a.out, a.build, a.date, len(e2) - nopt, len(ents) - nopt, len(news), total, nopt))
    print('mkserve: checked: nothing of the release dropped or changed; new lines: ' + ', '.join(app_paths))
    return 0


if __name__ == '__main__':
    sys.exit(main())
