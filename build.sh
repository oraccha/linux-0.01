#!/bin/sh
# Build everything for Linux 0.01 on QEMU:
#   out/floppy.img  boot floppy (boot sector + kernel), 1.44MB
#   out/hd.img      IDE disk: partition 1 = minix v1 root filesystem
# Compilation runs in an amd64 Debian container (gcc -m32, binutils, bin86).
#
#   ./build.sh            build all
#   ./build.sh clean      clean kernel and userland
set -e
cd "$(dirname "$0")"
IMG=linux001-build
run() { docker run --rm --platform linux/amd64 -v "$PWD":/work -w "/work/$1" "$IMG" sh -c "$2"; }

if ! docker image inspect "$IMG" >/dev/null 2>&1; then
	docker build --platform linux/amd64 -t "$IMG" .
fi

if [ "$1" = clean ]; then
	run src "make clean"
	run userland "make clean"
	exit 0
fi

run src "make"
run userland "make"

# the one surviving userland binary from the 0.01 release
mkdir -p out/dl
if [ ! -f out/dl/update ]; then
	curl -sfL -o out/dl/update.Z \
		https://mirror.cs.msu.ru/oldlinux.org/Linux.old/Linux-0.01/binaries/sbin/update.Z
	run out/dl "uncompress -c update.Z > update"
fi

cp src/Image out/floppy.img
truncate -s 1474560 out/floppy.img
# geometry must match HD_TYPE in src/include/linux/config.h (QEMU_HD)
python3 -I tools-modern/mkminix.py out/hd.img 20 16 63 rootfs.spec
