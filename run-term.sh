#!/bin/sh
# Boot Linux 0.01 with the VGA text console drawn in this terminal (curses).
# Quit: Esc then 2 opens the QEMU monitor; type "quit". (Esc 1 returns.)
# out/monitor.sock lets tools-modern/qtype.py type into the guest from
# another shell, e.g.  python3 tools-modern/qtype.py 'ls -l /bin\n'
cd "$(dirname "$0")"
rm -f out/monitor.sock
exec ./run.sh -display curses -monitor unix:out/monitor.sock,server,nowait "$@"
