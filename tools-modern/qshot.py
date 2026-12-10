#!/usr/bin/env python3
"""
qshot.py - boot QEMU headless, wait, dump the VGA screen to PNG, quit.

usage: qshot.py OUT.png SECONDS [KEYS] -- qemu-args...
KEYS (optional) is a string typed via the monitor's sendkey after SECONDS/2.
"""
import os, socket, struct, subprocess, sys, tempfile, time, zlib


def ppm_to_png(ppm, png):
    d = open(ppm, 'rb').read()
    parts = d.split(b'\n', 3)
    w, h = map(int, parts[1].split())
    px = parts[3]
    raw = b''.join(b'\0' + px[y * w * 3:(y + 1) * w * 3] for y in range(h))

    def chunk(t, b):
        return struct.pack('>I', len(b)) + t + b + struct.pack('>I', zlib.crc32(t + b) & 0xffffffff)
    open(png, 'wb').write(b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', w, h, 8, 2, 0, 0, 0))
                          + chunk(b'IDAT', zlib.compress(raw)) + chunk(b'IEND', b''))


KEYMAP = {' ': 'spc', '\n': 'ret', '/': 'slash', '-': 'minus', '.': 'dot', '=': 'equal',
          '>': 'shift-dot', '<': 'shift-comma', '|': 'shift-backslash', '"': 'shift-apostrophe',
          '*': 'shift-8', '&': 'shift-7', ';': 'semicolon', ':': 'shift-semicolon', ',': 'comma',
          '_': 'shift-minus', '$': 'shift-4'}


def keys(s):
    for ch in s:
        if ch in KEYMAP:
            yield KEYMAP[ch]
        elif ch.isupper():
            yield 'shift-' + ch.lower()
        else:
            yield ch


def main():
    sep = sys.argv.index('--')
    out, secs = sys.argv[1], float(sys.argv[2])
    typed = sys.argv[3] if sep > 3 else ''
    qargs = sys.argv[sep + 1:]
    tmp = tempfile.mkdtemp()
    sock = os.path.join(tmp, 'mon')
    p = subprocess.Popen(['qemu-system-i386', '-display', 'none',
                          '-monitor', 'unix:%s,server,nowait' % sock] + qargs)
    try:
        for _ in range(50):
            if os.path.exists(sock):
                break
            time.sleep(0.1)
        s = socket.socket(socket.AF_UNIX)
        s.connect(sock)
        def cmd(c):
            s.sendall((c + '\n').encode())
            time.sleep(0.05)
        if typed:
            time.sleep(secs / 2)
            for k in keys(typed):
                cmd('sendkey ' + k)
            time.sleep(secs / 2)
        else:
            time.sleep(secs)
        ppm = os.path.join(tmp, 's.ppm')
        cmd('screendump ' + ppm)
        time.sleep(0.5)
        ppm_to_png(ppm, out)
        cmd('quit')
    finally:
        try:
            p.wait(timeout=5)
        except subprocess.TimeoutExpired:
            p.kill()


if __name__ == '__main__':
    main()
