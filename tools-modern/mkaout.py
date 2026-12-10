#!/usr/bin/env python3
"""
mkaout.py - wrap a flat binary linked at 0 into a Linux 0.01 ZMAGIC a.out.

usage: mkaout.py FLAT.bin ENTRY END OUT
  ENTRY, END: hex addresses (from nm: _start, _end)
Layout expected by fs/exec.c: 32-byte header padded to 1024 bytes
(N_TXTOFF == BLOCK_SIZE), then text+data, loaded at virtual address 0.
Everything goes into a_text; a_bss = END - len(text).
"""
import struct
import sys

flat = open(sys.argv[1], 'rb').read()
entry, end = int(sys.argv[2], 16), int(sys.argv[3], 16)
magic = 0o413          # ZMAGIC; 0.01 compares the whole a_magic word (no machine id)
hdr = struct.pack('<8I', magic, len(flat), 0, max(0, end - len(flat)), 0, entry, 0, 0)
open(sys.argv[4], 'wb').write(hdr.ljust(1024, b'\0') + flat)
