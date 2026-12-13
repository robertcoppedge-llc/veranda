#!/usr/bin/env python3
r"""x16push: push a build from the laptop to Veranda Dev on the Commander X16 (over its Wi-Fi card),
and optionally run it there and bring back its RESULT.TXT.

    x16push [host] <project-dir | files ...> [--run [FILE.PRG]] [--fetch-result] [--project NAME]
            [--token TOKEN] [--port 6464] [--timeout 180] [--out DIR]
    x16push [host] --install "Veranda Dev.cvt" [--to VERANDA/APPS/Internet]     (install .cvt files)
    x16push --find                                                               (print the X16's address)

    x16push build\SNAKE.PRG --run --fetch-result
    x16push 192.168.4.77 build\SNAKE.PRG --run --fetch-result

- No host: the last address that worked (kept in ~/.x16push.json) is tried first; if it does not answer,
  the laptop's own /24 (--subnet 192.168.4 to name one) is probed on the port for Veranda Dev's "VDEV1"
  greeting, and the address found is kept. Finding the X16 does not pair or trust it: Veranda Dev still
  checks the token (AUTH) and the paired laptop address. The token is typed once (--token, or
  X16PUSH_TOKEN) and kept once the X16 has taken it; after a new token (T on the X16) give it again.
- --install FILE.cvt ...: Veranda Dev writes each file into the card's folder --to (default
  VERANDA/APPS/Internet) under a temporary name, checks its CRC-32 from the card, and only then renames
  it over the old one (the old file stays until the new one has its name). .cvt files under VERANDA/
  only; the kernel files (VERANDA.PRG, VERANDA.SYS, RBOOT) are not touched: Veranda Update does those.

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
import concurrent.futures
import json
import os
import re
import socket
import subprocess
import sys
import time
import zlib

MAXPRG = 38657
CHUNK = 1024
CFG = os.environ.get('X16PUSH_CFG') or os.path.join(os.path.expanduser('~'), '.x16push.json')
# Espressif's address blocks (the Wi-Fi card's module): a hint printed beside a find, never a test
ESPRESSIF = ('24:6f:28', '30:ae:a4', '7c:9e:bd', 'a4:cf:12', '84:cc:a8', '24:0a:c4', '3c:71:bf', '08:3a:f2',
             '10:52:1c', '58:bf:25', 'c8:2b:96', 'ec:94:cb', '4c:75:25', '94:b9:7e', 'e8:68:e7', 'b8:d6:1a',
             '9c:9c:1f', 'bc:dd:c2', 'cc:50:e3', 'd8:a0:1d', 'f0:08:d1', '30:c6:f7', '34:85:18', '40:f5:20')


def load_cfg():
    try:
        return json.load(open(CFG))
    except (OSError, ValueError):
        return {}


def save_cfg(cfg):
    try:
        json.dump(cfg, open(CFG, 'w'), indent=1)
    except OSError:
        pass


def local_subnet():
    """the laptop's own /24 ("192.168.4"): the address a UDP socket would leave from (nothing is sent)"""
    try:
        s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        s.connect(('192.168.4.1', 9))
        ip = s.getsockname()[0]
        s.close()
        if ip.count('.') == 3 and not ip.startswith('127.'):
            return ip.rsplit('.', 1)[0]
    except OSError:
        pass
    return '192.168.4'


def arp_macs():
    """{ip: mac} from the laptop's ARP table, for the hint"""
    try:
        t = subprocess.run(['arp', '-a'], capture_output=True, text=True, timeout=5).stdout
    except (OSError, subprocess.SubprocessError):
        return {}
    return {m.group(1): m.group(2).lower().replace('-', ':')
            for m in re.finditer(r'(\d+\.\d+\.\d+\.\d+)\s+([0-9a-fA-F]{2}(?:[-:][0-9a-fA-F]{2}){5})', t)}


def greeting(host, port, wait, connect_wait=1.0):
    """Veranda Dev's first line from host:port, or None (not open, or something else)"""
    try:
        s = socket.create_connection((host, port), timeout=min(wait, connect_wait))
    except OSError:
        return None
    try:
        s.settimeout(wait)
        buf = b''
        end = time.time() + wait
        while b'\n' not in buf and time.time() < end:
            d = s.recv(256)
            if not d:
                break
            buf += d
        l = buf.split(b'\n')[0].decode('latin-1').strip()
        return l if l.startswith('VDEV1') else None
    except OSError:
        return None
    finally:
        s.close()


def discover(port, subnet=None, cached=None, quiet=False):
    """the X16's address: the cached one if it still answers, else a probe of the /24"""
    if cached:
        if greeting(cached, port, 8.0):
            return cached
        if not quiet:
            print('x16push: %s does not answer: looking for the X16 on the network' % cached, file=sys.stderr)
    subnet = subnet or local_subnet()
    hosts = ['%s.%d' % (subnet, i) for i in range(1, 255)]

    def probe(h):                   # one connection each: the greeting is read from the one that opened
        return h if greeting(h, port, 8.0, connect_wait=0.6) else None
    with concurrent.futures.ThreadPoolExecutor(64) as ex:
        found = [h for h in ex.map(probe, hosts) if h]
    macs = arp_macs() if found else {}
    for h in found:
        mac = macs.get(h, '')
        if not quiet:
            print('x16push: Veranda Dev answers at %s%s' % (h, ' (MAC %s%s)' % (mac, ', an Espressif module' if mac.startswith(ESPRESSIF) else '') if mac else ''))
    return found[0] if found else None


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


def connect(host, port, token, quiet=False, tries=3):
    for n in range(tries):          # (the X16 may still be finishing the last session: a short wait, again)
        try:
            k = Link(host, port)
            hello = k.line()
            break
        except (OSError, ConnectionError):
            if n == tries - 1:
                raise
            time.sleep(2.5)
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


def install(k, path, to, bad_crc=False):
    name = os.path.basename(path)
    if not name.lower().endswith('.cvt'):
        raise Refused('%s: only .cvt programs can be installed' % name)
    data = open(path, 'rb').read()
    crc = zlib.crc32(data) & 0xFFFFFFFF
    dest = to.strip('/\\').replace('\\', '/') + '/' + name
    t = time.time()
    k.ask('INSTALL %d %08x %s' % (len(data), crc ^ (1 if bad_crc else 0), dest.replace(' ', '%20')))      # GO
    for i in range(0, len(data), CHUNK):
        k.s.sendall(data[i:i + CHUNK])
        if i + CHUNK < len(data):
            r = k.line()
            if not r.startswith('ACK'):
                raise Refused(r)
    r = k.line()
    if r != 'OK %08x installed' % crc:
        raise Refused(r)
    print('x16push: installed %s on the X16 (%d bytes, CRC-32 %08x checked on the card; the old file stayed until it verified; %.1f s)'
          % (dest, len(data), crc, time.time() - t))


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
    a.add_argument('args', nargs='*', help='[host] files (a first argument that looks like an address is the host)')
    a.add_argument('--run', nargs='?', const=True)
    a.add_argument('--fetch-result', action='store_true')
    a.add_argument('--project')
    a.add_argument('--token')
    a.add_argument('--port', type=int, default=6464)
    a.add_argument('--timeout', type=int, default=180)
    a.add_argument('--out', default='x16-results')
    a.add_argument('--find', action='store_true', help="print the X16's address and stop")
    a.add_argument('--subnet', help="the /24 to probe, as 192.168.4 (default: the laptop's own)")
    a.add_argument('--install', action='store_true', help='the files are .cvt programs to install on the X16')
    a.add_argument('--to', default='VERANDA/APPS/Internet', help='(--install) the folder on the card')
    a.add_argument('--no-size-check', action='store_true', help=argparse.SUPPRESS)  # (tests: let the X16 refuse)
    a.add_argument('--bad-crc', action='store_true', help=argparse.SUPPRESS)        # (tests: a wrong CRC-32)
    o = a.parse_intermixed_args(argv)
    args = list(o.args)
    host = None
    if args and re.match(r'^[0-9]{1,3}(\.[0-9]{1,3}){3}$', args[0]) and not os.path.exists(args[0]):
        host = args.pop(0)
    cfg = load_cfg()
    if not host:
        host = discover(o.port, o.subnet, cfg.get('host'))
        if not host:
            print('x16push: no Veranda Dev answers on %s.x port %d: is it open on the X16 (Veranda > Internet)?'
                  % (o.subnet or local_subnet(), o.port), file=sys.stderr)
            return 1
        if cfg.get('host') != host:
            cfg['host'] = host
            save_cfg(cfg)
            print('x16push: the X16 is at %s (kept)' % host)
    elif cfg.get('host') != host:
        cfg['host'] = host
        save_cfg(cfg)
    if o.find:
        print(host)
        return 0
    if not args:
        print('x16push: nothing to push', file=sys.stderr)
        return 1
    files = []
    project = o.project
    for f in args:
        if os.path.isdir(f):
            files += sorted(os.path.join(f, n) for n in os.listdir(f) if os.path.isfile(os.path.join(f, n)))
            project = project or os.path.basename(os.path.abspath(f))
        else:
            files.append(f)
    prgs = [f for f in files if f.upper().endswith('.PRG')]
    project = project or (os.path.splitext(os.path.basename(prgs[0] if prgs else files[0]))[0])
    project = ''.join(ch for ch in project if ch.isalnum() or ch in '-_.')[:16] or 'PROJECT'
    token = o.token or os.environ.get('X16PUSH_TOKEN') or cfg.get('token')
    if not token:
        print('x16push: give the token Veranda Dev shows (--token XXXXXX); it is kept for next time', file=sys.stderr)
        return 1
    runf = None
    if o.run and not o.install:
        runf = os.path.basename(o.run if isinstance(o.run, str) else (prgs[0] if len(prgs) == 1 else ''))
        if not runf:
            print('x16push: --run needs the PRG to run (several or none pushed)', file=sys.stderr)
            return 1
    try:
        k, _ = connect(host, o.port, token)
        if o.token and cfg.get('token') != o.token:     # (kept once the X16 has taken it)
            cfg['token'] = o.token
            save_cfg(cfg)
        try:
            if o.install:
                for f in files:
                    install(k, f, o.to, bad_crc=o.bad_crc)
                k.send('BYE')
            else:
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
        if 'token' in str(e):
            print('x16push: the token is wrong or was changed on the X16 (T): give the one it shows with --token', file=sys.stderr)
        return 2
    except (OSError, ConnectionError) as e:
        print('x16push: %s' % e, file=sys.stderr)
        return 1
    if runf and o.fetch_result:
        try:
            return fetch(host, o.port, token, project, o.timeout, o.out)
        except Refused as e:
            print('x16push: refused: %s' % e, file=sys.stderr)
            return 2
    return 0


if __name__ == '__main__':
    sys.exit(main())
