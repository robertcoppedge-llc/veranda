#!/usr/bin/env python3
"""A fake Zimodem for Veranda Wi-Fi tests: the Wi-Fi commands only.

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


def main():
    a = argparse.ArgumentParser()
    a.add_argument('--port', type=int, default=6464)
    a.add_argument('--log')
    a.add_argument('--scenario', default='home', choices=sorted(SCENARIOS))
    a.add_argument('--scan', type=float, default=1.5, help='seconds a scan takes')
    a.add_argument('--join', type=float, default=2.0, help='seconds a join takes')
    o = a.parse_args()
    logf = open(o.log, 'a') if o.log else None
    srv = socket.socket()
    srv.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
    srv.bind(('127.0.0.1', o.port))
    srv.listen(1)
    print('fakezim: listening on 127.0.0.1:%d' % o.port, flush=True)
    c, _ = srv.accept()
    m = Modem(SCENARIOS[o.scenario], logf, o.scan, o.join)
    m.log('client connected')

    def send():
        if m.out:
            c.sendall(bytes(m.out))
            m.out.clear()
    m.flush_now = send
    buf = b''
    while True:
        d = c.recv(256)
        if not d:
            break
        for b in d:
            ch = bytes([b])
            if m.echo and b != 0x11:
                m.out += ch
            if b in (13, 10):
                line = buf.decode('latin-1').strip()
                buf = b''
                if line:
                    m.command(line)
            elif b >= 32:
                buf += ch
        send()
    m.log('client gone')


if __name__ == '__main__':
    sys.exit(main())
