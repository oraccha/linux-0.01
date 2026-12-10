#!/bin/sh
# Boot Linux 0.01 in QEMU. The disk geometry is pinned to match
# HD_TYPE in src/include/linux/config.h; 0.01 has no geometry probing.
cd "$(dirname "$0")"
exec qemu-system-i386 -m 16 \
	-drive file=out/floppy.img,if=floppy,format=raw \
	-drive file=out/hd.img,if=none,id=hd0,format=raw \
	-device ide-hd,drive=hd0,bus=ide.0,cyls=20,heads=16,secs=63 \
	-boot a "$@"
