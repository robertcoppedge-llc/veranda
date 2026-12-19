#!/usr/bin/env python3
"""A fake Zimodem for Veranda Wi-Fi and Veranda Dev tests: the Wi-Fi commands, and (phase 3) the
server side in command mode (class Server).

    python3 tools/wifi/fakezim.py [--port 6464] [--log FILE] [--scenario home]

It listens on 127.0.0.1:<port> for one client: x16emu from veranda-x16/x16-emulator
(branch modem) started with  -uartclock 14.7456 -uart 9FE0 tcp:127.0.0.1:<port>.
The emulator paces the bytes at the UART's rate; this side only sees bytes.

Modelled on Zimodem's source (github.com/bozimmerman/Zimodem, Apache-2.0; read, not
copied): zcommand.ino doWiFiCommand / doInfoCommand / showInitMessage. Output formats:
  ATW            one line per network: "SSID (RSSI)" then "*" if encrypted, else " "
  ATW"S,P"       OK when it joins, ERROR otherwise (the real one blocks up to 10 s)
  ATI            banner, "CONNECTED TO <ssid> (<ip>)" / "ERROR ON <ssid>" / "INITIALIZED", "READY."
  ATI2 ATI3 ATI6 the IP (0.0.0.0 when not joined), the stored SSID, the MAC
  AT&W           saves (logged with the baud rate it was saved at)
Hidden networks are never listed by ATW but can be joined by name, as on the ESP32.
"""
import argparse
import select
import socket
import sys
import time

SCENARIOS = {
    # name: [(ssid, rssi, password or None for open, hidden)]
    'home': [
        ('Neighbours-2.4', -71, 'x', False),
        ('CoffeeShop', -80, None, False),
        ('Pringles', -48, 'crunchy123', True),      # hidden: the case seen on the board
        ('Mesh Node (2)', -66, 'x', False),
    ],
}


class Modem:
    def __init__(self, nets, log, scan_s, join_s):
        self.nets = nets
        self.logf = log
        self.scan_s = scan_s
        self.join_s = join_s
        self.echo = True
        self.baud = 115200
        self.saved = {'ssid': '', 'pw': '', 'baud': 115200}
        self.ssid = ''
        self.pw = ''
        self.joined = False
        self.out = bytearray()

    def log(self, s):
        if self.logf:
            self.logf.write('%.3f %s\n' % (time.time(), s))
            self.logf.flush()

    def line(self, s):
        self.out += s.encode('latin-1') + b'\r\n'

    def result(self, ok):
        self.line('OK' if ok else 'ERROR')

    def command(self, cmd):
        self.log('cmd %r at %d' % (cmd, self.baud))
        u = cmd.upper()
        if not u.startswith('AT'):
            return
        body = cmd[2:]
        ub = body.upper()
        if ub == '' or ub in ('Z', 'H', 'H0', '&L') or ub.startswith(('E0', 'E1', 'V', 'X', 'Q', 'S', 'F', '&M', '&D')):
            if ub.startswith('E0'):
                self.echo = False
            elif ub.startswith('E1'):
                self.echo = True
            return self.result(True)
        if ub.startswith('B'):
            try:
                rate = int(body[1:])
            except ValueError:
                return self.result(False)
            self.result(True)
            self.flush_now()
            time.sleep(0.02)
            self.baud = rate
            return
        if ub == 'C':           # Zimodem's doConnectCommand: not connected, nothing typed: join the saved network
            if self.joined or not self.ssid:
                return self.result(False)
            time.sleep(self.join_s)
            for s, r, p, h in self.nets:
                if s == self.ssid and (p is None or p == self.pw):
                    self.joined = True
                    self.log('RECONNECTED %r (ATC)' % s)
                    return self.result(True)
            self.log('RECONNECT FAILED %r (ATC)' % self.ssid)
            return self.result(False)
        if ub == '&W':
            self.saved = {'ssid': self.ssid, 'pw': self.pw if self.joined else self.saved['pw'], 'baud': self.baud}
            self.log('SAVED ssid=%r baud=%d' % (self.ssid, self.baud))
            return self.result(True)
        if ub in ('I', 'I0'):
            self.line('')
            self.line('Zimodem ESP32 Firmware v4.0.2 (fake)')
            self.line('sdk=fake chipid=0 cpu@240')
            self.line('tot=4096k heap=200k fsize=1024k')
            if self.ssid:
                self.line('CONNECTED TO %s (%s)' % (self.ssid, self.ip()) if self.joined else 'ERROR ON ' + self.ssid)
            else:
                self.line('INITIALIZED')
            self.line('READY.')
            return self.result(True)
        if ub == 'I2':
            self.line(self.ip())
            return self.result(True)
        if ub == 'I3':
            self.line(self.ssid)
            return self.result(True)
        if ub == 'I6':
            self.line('24:6F:28:AA:BB:CC')
            return self.result(True)
        if ub.startswith('+PING'):
            return self.result(self.joined)
        if ub.startswith('W'):
            arg = body[1:]
            if arg.startswith('"'):
                arg = arg.strip('"')
                ssid, _, pw = arg.partition(',')
                time.sleep(self.join_s)
                for s, r, p, h in self.nets:
                    if s == ssid and (p is None or p == pw):
                        self.ssid, self.pw, self.joined = s, pw, True
                        self.log('JOINED %r' % s)
                        return self.result(True)
                self.joined = False
                self.log('JOIN FAILED %r' % ssid)
                return self.result(False)
            n = None
            if arg.isdigit() and int(arg) > 0:
                n = int(arg)
            time.sleep(self.scan_s)
            shown = [x for x in self.nets if not x[3]]
            if n:
                shown = shown[:n]
            for s, r, p, h in shown:
                self.line('%s (%d)%s' % (s, r, ' ' if p is None else '*'))
            return self.result(True)
        self.result(False)

    def ip(self):
        return '192.168.4.77' if self.joined else '0.0.0.0'

    def flush_now(self):
        pass


def crc8(data):
    """Dallas/Maxim CRC-8 (0x8C reflected, from 0): Zimodem's packet check, as Veranda's tcp.c checks it"""
    c = 0
    for b in data:
        c ^= b
        for _ in range(8):
            c = (c >> 1) ^ 0x8C if c & 1 else c >> 1
    return c


class Server:
    """(phase 3) Zimodem's server side in command mode, for Veranda Dev: ATA<port> listens (here on
    127.0.0.1:<port>, or --listen-port), an incoming connection says "CONNECT <id>" (S0=1, S41=0),
    ATC<id> makes it current, ATC0 lists "CONNECTED <id> <host>:<port>", ATT<n> + n bytes go to the
    current connection, each XON (ATF3) gets one packet "[ id size crc8 ]" + bytes or an empty one,
    "NO CARRIER <id>" once the other side has closed and everything was read, ATH<id> hangs up.
    Read from zcommand.ino (acceptNewConnection, doAnswerCommand, doConnectCommand, headerOut)."""

    def __init__(self, m, listen_port):
        self.m = m
        self.listen_port = listen_port
        self.listeners = {}
        self.conns = {}
        self.current = 0
        self.next_id = 1
        self.att = 0
        self.dial = {}                  # (host, port) the modem may dial -> (host, port) on this machine

    def socks(self):
        return list(self.listeners.values()) + [k['sock'] for k in self.conns.values() if not k['closed']]

    def readable(self, s):
        for port, l in self.listeners.items():
            if s is l:
                n, addr = l.accept()
                i = self.next_id
                self.next_id += 1
                self.conns[i] = {'sock': n, 'buf': bytearray(), 'closed': False, 'host': addr[0], 'port': addr[1]}
                self.m.log('ACCEPT %d from %s:%d' % (i, addr[0], addr[1]))
                self.m.line('CONNECT %d' % i)
                return
        for i, k in self.conns.items():
            if s is k['sock']:
                try:
                    d = s.recv(4096)
                except OSError:
                    d = b''
                if d:
                    k['buf'] += d
                else:
                    k['closed'] = True
                    self.m.log('PEER CLOSED %d' % i)
                return

    def xon(self):
        order = sorted(self.conns, key=lambda i: i != self.current)
        for i in order:
            k = self.conns[i]
            if k['buf']:
                p = bytes(k['buf'][:254])
                del k['buf'][:254]
                self.m.out += ('[ %d %d %d ]\r\n' % (i, len(p), crc8(p))).encode() + p
                return
        for i in order:
            k = self.conns[i]
            if k['closed']:
                self.m.line('NO CARRIER %d %s:%d' % (i, k['host'], k['port']))
                del self.conns[i]
                return
        self.m.out += b'[ 0 0 0 ]\r\n'

    def att_byte(self, b):
        k = self.conns.get(self.current)
        if k and not k['closed']:
            try:
                k['sock'].sendall(bytes([b]))
            except OSError:
                k['closed'] = True
        self.att -= 1
        if not self.att:
            self.m.result(True)

    def hang(self, i):
        k = self.conns.pop(i, None)
        if k:
            try:
                k['sock'].close()
            except OSError:
                pass
            self.m.log('HANGUP %d' % i)

    def command(self, line):
        """1: taken here"""
        u = line.upper()
        if not u.startswith('AT'):
            return 0
        b = u[2:]
        num = b[1:]
        if b.startswith('A') and num.isdigit() and int(num) > 0:
            port = int(num)
            if port not in self.listeners:
                l = socket.socket()
                l.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
                l.bind(('127.0.0.1', self.listen_port or port))
                l.listen(8)
                self.listeners[port] = l
                self.m.log('LISTEN %d (host port %d)' % (port, self.listen_port or port))
            self.m.result(True)
            return 1
        if b == 'C0':
            for i, k in self.conns.items():
                self.m.line('%s %d %s:%d' % ('NO CARRIER' if k['closed'] else 'CONNECTED', i, k['host'], k['port']))
            for i, port in enumerate(self.listeners, 1):
                self.m.line('LISTENING %d *:%d' % (i, port))
            self.m.result(True)
            return 1
        if b.startswith('C') and '"' in line:      # ATC"host:port": a connection the X16 opens (Find PC, Check)
            arg = line[line.index('"') + 1:].rstrip('"')
            host, _, ps = arg.rpartition(':')
            try:
                port = int(ps)
            except ValueError:
                port = 0
            tgt = self.dial.get((host, port))
            if not tgt:
                self.m.log('DIAL %s:%d refused' % (host, port))
                self.m.line('NO ANSWER')
                return 1
            try:
                s = socket.create_connection(tgt, timeout=3)
            except OSError:
                self.m.line('NO ANSWER')
                return 1
            i = self.next_id
            self.next_id += 1
            self.conns[i] = {'sock': s, 'buf': bytearray(), 'closed': False, 'host': host, 'port': port}
            self.current = i
            self.m.log('DIAL %d %s:%d -> %s:%d' % (i, host, port, tgt[0], tgt[1]))
            self.m.line('CONNECT %d' % i)
            return 1
        if b.startswith('C') and num.isdigit():
            ok = int(num) in self.conns
            if ok:
                self.current = int(num)
            self.m.result(ok)
            return 1
        if b.startswith('T') and num.isdigit():
            self.att = int(num)
            if not self.att:
                self.m.result(True)
            return 1
        if b == 'H' or (b.startswith('H') and num.isdigit()):
            for i in (list(self.conns) if b == 'H' else [int(num)]):
                self.hang(i)
            self.m.result(True)
            return 1
        if b in ('Z', 'N0'):
            for i in list(self.conns):
                self.hang(i)
            for l in self.listeners.values():
                l.close()
            self.listeners.clear()
            self.m.log('LISTENERS CLOSED (%s)' % b)
            self.m.result(True)
            return 1
        return 0


def main():
    a = argparse.ArgumentParser()
    a.add_argument('--port', type=int, default=6464)
    a.add_argument('--log')
    a.add_argument('--scenario', default='home', choices=sorted(SCENARIOS))
    a.add_argument('--scan', type=float, default=1.5, help='seconds a scan takes')
    a.add_argument('--join', type=float, default=2.0, help='seconds a join takes')
    a.add_argument('--listen-port', type=int, default=0, help='(server mode) the host port an ATA<port> listener takes')
    a.add_argument('--joined', action='store_true', help='start joined to Pringles (as a card that saved it)')
    a.add_argument('--dial', action='append', default=[], help='HOST:PORT=HPORT: let the X16 dial HOST:PORT, connected to 127.0.0.1:HPORT here')
    a.add_argument('--saved-down', action='store_true', help='start with Pringles saved but not connected (the modem still connecting after power-on: ATC joins it)')
    a.add_argument('--join-after', type=float, default=0, help='seconds after the client connects, join Pringles on our own (the icon should follow)')
    o = a.parse_args()
    logf = open(o.log, 'a') if o.log else None
    srv = socket.socket()
    srv.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
    srv.bind(('127.0.0.1', o.port))
    srv.listen(1)
    print('fakezim: listening on 127.0.0.1:%d' % o.port, flush=True)
    c, _ = srv.accept()
    m = Modem(SCENARIOS[o.scenario], logf, o.scan, o.join)
    if o.joined:
        m.ssid, m.pw, m.joined = 'Pringles', 'crunchy123', True
    if o.saved_down:
        m.ssid, m.pw, m.joined = 'Pringles', 'crunchy123', False
    sv = Server(m, o.listen_port)
    for d in o.dial:
        a1, _, a2 = d.partition('=')
        h, _, p = a1.rpartition(':')
        sv.dial[(h, int(p))] = ('127.0.0.1', int(a2))
    m.log('client connected')
    join_at = time.time() + o.join_after if o.join_after else 0

    def send():
        if m.out:
            c.sendall(bytes(m.out))
            m.out.clear()
    m.flush_now = send
    buf = b''
    while True:
        if join_at and time.time() >= join_at and not m.joined:
            m.ssid, m.pw, m.joined = 'Pringles', 'crunchy123', True
            m.log("LINK UP 'Pringles'")
            join_at = 0
        r, _, _ = select.select([c] + sv.socks(), [], [], 0.05)
        for s in r:
            if s is not c:
                sv.readable(s)
        if c in r:
            d = c.recv(256)
            if not d:
                break
            for b in d:
                if sv.att:
                    sv.att_byte(b)
                    continue
                if b == 0x11:
                    sv.xon()
                    continue
                ch = bytes([b])
                if m.echo:
                    m.out += ch
                    if b in (13, 10):     # Zimodem echoes the end of a line as its EOLN, CR LF (echoEOLN): vrnet ends a line at LF only
                        m.out += b'\n' if b == 13 else b'\r'
                if b in (13, 10):
                    line = buf.decode('latin-1').strip()
                    buf = b''
                    if line and not sv.command(line):
                        m.command(line)
                elif b >= 32:
                    buf += ch
        send()
    m.log('client gone')


if __name__ == '__main__':
    sys.exit(main())
