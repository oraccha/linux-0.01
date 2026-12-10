# Root filesystem for Linux 0.01 (minix v1), consumed by tools-modern/mkminix.py
dir  /bin
dir  /dev
dir  /etc
dir  /usr
dir  /usr/root
dir  /tmp      777
# init (init/main.c) runs /bin/update and /bin/sh on /dev/tty0
file /bin/update  out/dl/update      755   # original 1991 binary (oldlinux.org)
file /bin/sh      out/dl/bash        755   # bash 1.05 binary from the 0.11 rootimage
file /bin/msh     userland/bin/sh    755   # minimal stand-in shell (userland/sh.c)
file /bin/ls      userland/bin/ls    755
file /bin/cat     userland/bin/cat   755
file /bin/echo    userland/bin/echo  755
file /bin/mkdir   userland/bin/mkdir 755
file /bin/rm      userland/bin/rm    755
file /bin/sync    userland/bin/sync  755
file /etc/motd    motd.txt           644
chr  /dev/tty0  4 0
chr  /dev/tty   5 0
blk  /dev/hd0   3 0
blk  /dev/hd1   3 1
