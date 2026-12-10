"""Type text into a guest started by run-term.sh, via the QEMU monitor socket.
usage: qtype.py TEXT [SOCK]   (TEXT may contain \\n for Enter)"""
import os, socket, sys, time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from qshot import keys

text = sys.argv[1].encode().decode('unicode_escape')
sock = sys.argv[2] if len(sys.argv) > 2 else os.path.join(
    os.path.dirname(os.path.abspath(__file__)), '..', 'out', 'monitor.sock')
s = socket.socket(socket.AF_UNIX)
s.connect(sock)
for k in keys(text):
    s.sendall(('sendkey %s\n' % k).encode())
    time.sleep(0.05)
time.sleep(0.2)
s.close()
