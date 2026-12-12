#!/usr/bin/env python3
r"""x16push: push a build from the laptop to Veranda Dev on the Commander X16 (over its Wi-Fi card),
and optionally run it there and bring back its RESULT.TXT.

    x16push <host> <project-dir | files ...> [--run [FILE.PRG]] [--fetch-result] [--project NAME]
            [--token TOKEN] [--port 6464] [--timeout 180] [--out DIR]

    x16push 192.168.4.77 build\SNAKE.PRG --run --fetch-result

PUSH only: Veranda Dev listens while it is open on the X16 (its window shows the X16's address,
the port and the token); this tool connects to it. Nothing on the X16 asks the laptop for anything.

- Files go to /DEV/<project>/ on the X16's card. <project>: --project, else the folder's name (a
  folder pushed: every file directly in it), else the first PRG's name without .PRG.
- --run: BASIC runs the PRG (the only PRG pushed, or the one named) with Veranda kept in memory;
  when the program ends (back to BASIC's READY), Veranda and Veranda Dev come back.
  A PRG must load at $0801 and be 38,657 bytes at most (Veranda's own limit beside the kept
  Veranda); bigger ones are refused here before anything is sent (and by the X16 too).
- --fetch-result: after the run, connect again every few seconds (until --timeout) until Veranda
  Dev is back and says the program wrote RESULT.TXT; fetch it, check its CRC-32, print it, and
  save it to --out (default x16-results/<project>/RESULT.TXT).
- The token: --token (kept per host in ~/.x16push.json for next time), else X16PUSH_TOKEN, else
  the kept one.
Exit: 0 ok, 1 error (connection, CRC), 2 refused by the X16 (token, size, name), 3 timed out.

Protocol: docs/wifi-phase3-notes.md (branch wifi of robertcoppedge-llc/veranda). MIT, Copyright (c)
2026 Robert Coppedge. Written with AI assistance."""
import argparse
import json
import os
import socket
import sys
import time
import zlib

MAXPRG = 38657
CHUNK = 1024
CFG = os.path.join(os.path.expanduser('~'), '.x16push.json')


class Refused(Exception):
    pass


class Link:
    def __init__(self, host, port, timeout=20):
        self.s = socket.create_connection((host, port), timeout=timeout)
        self.s.settimeout(timeout)
        self.buf = b''

    def line(self):
        while b'\n' not in self.buf:
            d = self.s.recv(4096)
            if not d:
                raise ConnectionError('the X16 closed the connection')
            self.buf += d
        l, _, self.buf = self.buf.partition(b'\n')
        return l.decode('latin-1').rstrip('\r')

    def bytes(self, n):
        while len(self.buf) < n:
            d = self.s.recv(4096)
            if not d:
                raise ConnectionError('the X16 closed the connection')
            self.buf += d
        b, self.buf = self.buf[:n], self.buf[n:]
        return b

    def send(self, s):
        self.s.sendall(s.encode('latin-1') + b'\n')

    def ask(self, s):
        self.send(s)
        r = self.line()
        if r.startswith('ERR'):
            raise Refused(r)
        return r

    def close(self):
        try:
            self.s.close()
        except OSError:
            pass


def connect(host, port, token, quiet=False):
    k = Link(host, port)
    hello = k.line()
    if not hello.startswith('VDEV1'):
        k.close()
        raise ConnectionError('not Veranda Dev: %r' % hello)
    k.ask('AUTH ' + token)
    if not quiet:
        print('x16push: connected to Veranda Dev on %s:%d (%s)' % (host, port, hello))
    return k, dict(w.split('=', 1) for w in hello.split()[1:] if '=' in w)


def put(k, project, path, check=True):
    name = os.path.basename(path)
    data = open(path, 'rb').read()
    if check and name.upper().endswith('.PRG'):
        if len(data) > MAXPRG:
            raise Refused('%s is %d bytes: a PRG run beside Veranda may be %d bytes at most' % (name, len(data), MAXPRG))
        if data[:2] != b'\x01\x08':
            raise Refused('%s does not load at $0801 (BASIC could not RUN it from Veranda)' % name)
    crc = zlib.crc32(data) & 0xFFFFFFFF
    t = time.time()
    k.ask('PUT %s %s %d %08x' % (project, name, len(data), crc))      # GO
    for i in range(0, max(len(data), 1), CHUNK):
        k.s.sendall(data[i:i + CHUNK])
        if i + CHUNK < len(data):
            r = k.line()
            if not r.startswith('ACK'):
                raise Refused(r)
    r = k.line()
    if r != 'OK %08x' % crc:
        raise Refused(r)
    dt = time.time() - t
    print('x16push: %s -> /DEV/%s/%s, %d bytes, CRC-32 %08x checked on the card (%.1f s, %.0f B/s)'
          % (name, project, name, len(data), crc, dt, len(data) / dt if dt else 0))


def fetch(host, port, token, project, timeout, outdir):
    end = time.time() + timeout
    print('x16push: waiting for the program to end and Veranda Dev to come back (up to %d s)' % timeout)
    while time.time() < end:
        try:
            k, h = connect(host, port, token, quiet=True)
        except (OSError, ConnectionError):
            time.sleep(3)
            continue
        try:
            if h.get('result') != '1' or h.get('last') != project:
                k.send('BYE')
                k.close()
                time.sleep(3)
                continue
            k.send('GET ' + project)
            r = k.line()
            if r == 'NONE':
                raise Refused('no RESULT.TXT')
            if not r.startswith('DATA '):
                raise Refused(r)
            _, n, c = r.split()
            data = k.bytes(int(n))
            if '%08x' % (zlib.crc32(data) & 0xFFFFFFFF) != c:
                raise ConnectionError('RESULT.TXT came damaged (CRC-32)')
            k.send('BYE')
            k.line()
            k.close()
            p = os.path.join(outdir, project)
            os.makedirs(p, exist_ok=True)
            with open(os.path.join(p, 'RESULT.TXT'), 'wb') as f:
                f.write(data)
            print('x16push: RESULT.TXT (%d bytes, saved in %s):' % (len(data), p))
            print(data.decode('latin-1').replace('\r\n', '\n').replace('\r', '\n').rstrip('\n'))
            return 0
        finally:
            k.close()
    print('x16push: no result in %d s' % timeout, file=sys.stderr)
    return 3


def main(argv=None):
    a = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    a.add_argument('host')
    a.add_argument('files', nargs='+')
    a.add_argument('--run', nargs='?', const=True)
    a.add_argument('--fetch-result', action='store_true')
    a.add_argument('--project')
    a.add_argument('--token')
    a.add_argument('--port', type=int, default=6464)
    a.add_argument('--timeout', type=int, default=180)
    a.add_argument('--out', default='x16-results')
    a.add_argument('--no-size-check', action='store_true', help=argparse.SUPPRESS)  # (tests: let the X16 refuse)
    o = a.parse_args(argv)
    files = []
    project = o.project
    for f in o.files:
        if os.path.isdir(f):
            files += sorted(os.path.join(f, n) for n in os.listdir(f) if os.path.isfile(os.path.join(f, n)))
            project = project or os.path.basename(os.path.abspath(f))
        else:
            files.append(f)
    prgs = [f for f in files if f.upper().endswith('.PRG')]
    project = project or (os.path.splitext(os.path.basename(prgs[0] if prgs else files[0]))[0])
    project = ''.join(ch for ch in project if ch.isalnum() or ch in '-_.')[:16] or 'PROJECT'
    cfg = {}
    try:
        cfg = json.load(open(CFG))
    except (OSError, ValueError):
        pass
    token = o.token or os.environ.get('X16PUSH_TOKEN') or cfg.get(o.host)
    if not token:
        print('x16push: give the token Veranda Dev shows (--token XXXXXX)', file=sys.stderr)
        return 1
    if o.token:
        cfg[o.host] = o.token
        try:
            json.dump(cfg, open(CFG, 'w'), indent=1)
        except OSError:
            pass
    runf = None
    if o.run:
        runf = os.path.basename(o.run if isinstance(o.run, str) else (prgs[0] if len(prgs) == 1 else ''))
        if not runf:
            print('x16push: --run needs the PRG to run (several or none pushed)', file=sys.stderr)
            return 1
    try:
        k, _ = connect(o.host, o.port, token)
        try:
            for f in files:
                put(k, project, f, check=not o.no_size_check)
            if runf:
                k.ask('RUN %s %s' % (project, runf))
                print('x16push: running /DEV/%s/%s on the X16' % (project, runf))
            else:
                k.send('BYE')
        finally:
            k.close()
    except Refused as e:
        print('x16push: refused: %s' % e, file=sys.stderr)
        return 2
    except (OSError, ConnectionError) as e:
        print('x16push: %s' % e, file=sys.stderr)
        return 1
    if runf and o.fetch_result:
        try:
            return fetch(o.host, o.port, token, project, o.timeout, o.out)
        except Refused as e:
            print('x16push: refused: %s' % e, file=sys.stderr)
            return 2
    return 0


if __name__ == '__main__':
    sys.exit(main())
