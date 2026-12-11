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
# oldlinux.org's file archive, now hosted on GitHub (served from a nearby CDN)
OLD=https://raw.githubusercontent.com/oldlinux-web/oldlinux-files/master
sha256() { if command -v sha256sum >/dev/null; then sha256sum "$1"; else shasum -a 256 "$1"; fi | cut -d' ' -f1; }
# fetch URL FILE SHA256: download once, refuse a file whose hash differs
fetch() {
	[ -f "$2" ] || curl -sfL -o "$2" "$1"
	if [ "$(sha256 "$2")" != "$3" ]; then
		echo "build.sh: $2: SHA-256 mismatch (from $1)" >&2
		rm -f "$2"
		exit 1
	fi
}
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
fetch $OLD/Linux-0.01/binaries/sbin/update.Z out/dl/update.Z \
	f56f0fc5924caf3e8849e3133eb59da51e69b6c2401c38206220229ac83f8381
[ -f out/dl/update ] || run out/dl "uncompress -c update.Z > update"

# bash: the 0.01 bash.Z (bash 1.08) is not on any surviving mirror. The
# oldest Linux bash binary left is bash 1.05 (no job control) on the
# rootimage that goes with the original, unmodified 0.11 bootimage.
fetch $OLD/images/rootimage-0.11-for-orig out/dl/rootimage-0.11 \
	7c7abe17390084f1c2c9476c12fb872ac475d6e158253a0435995976d34f59f2
[ -f out/dl/bash ] ||
	python3 -I tools-modern/minixget.py out/dl/rootimage-0.11 0 extract /bin/sh out/dl/bash

cp src/Image out/floppy.img
truncate -s 1474560 out/floppy.img
# geometry must match HD_TYPE in src/include/linux/config.h (QEMU_HD)
python3 -I tools-modern/mkminix.py out/hd.img 20 16 63 rootfs.spec
