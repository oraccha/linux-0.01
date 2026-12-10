#!/usr/bin/env python3
"""
mkminix.py - build a hard-disk image for Linux 0.01 without root/loop mounts.

  * MBR with one partition (type 0x81, Minix) starting at sector `secs`
    (cylinder 0, head 1), covering the rest of the disk
  * that partition formatted as a Minix v1 filesystem (1 KiB blocks,
    14-char names, 32-byte inodes, magic 0x137F) - what 0.01's fs/ expects
  * populated from a spec of directories, files and device nodes

usage: mkminix.py OUT.img CYLS HEADS SECS SPEC
SPEC lines (whitespace separated, '#' comments):
    dir  /path            [mode]
    file /path  hostfile  [mode]
    chr  /path  major minor [mode]
    blk  /path  major minor [mode]
"""
import os
import struct
import sys
import time

BLOCK = 1024
S_IFDIR, S_IFREG, S_IFCHR, S_IFBLK = 0o040000, 0o100000, 0o020000, 0o060000


class MinixFS:
    def __init__(self, nblocks, ninodes=None):
        self.nblocks = nblocks
        self.ninodes = ninodes or min(65535, max(64, nblocks // 3))
        self.ninodes = (self.ninodes + 31) // 32 * 32
        bits = BLOCK * 8
        self.imap_blocks = (self.ninodes + 1 + bits - 1) // bits
        self.inode_blocks = self.ninodes * 32 // BLOCK
        # zmap covers zones [firstdata, nblocks); solve iteratively
        self.zmap_blocks = 1
        while True:
            self.firstdata = 2 + self.imap_blocks + self.zmap_blocks + self.inode_blocks
            need = (nblocks - self.firstdata + 1 + bits - 1) // bits
            if need <= self.zmap_blocks:
                break
            self.zmap_blocks = need
        self.img = bytearray(nblocks * BLOCK)
        self.inodes = {}          # ino -> dict
        self.next_ino = 1
        self.next_zone = self.firstdata
        self.now = int(time.time())

    # -- allocation --------------------------------------------------------
    def alloc_zone(self):
        z = self.next_zone
        if z >= self.nblocks:
            raise SystemExit('filesystem full')
        self.next_zone += 1
        return z

    def new_inode(self, mode, nlinks=1):
        ino = self.next_ino
        self.next_ino += 1
        if ino > self.ninodes:
            raise SystemExit('out of inodes')
        self.inodes[ino] = dict(mode=mode, uid=0, size=0, time=self.now, gid=0,
                                nlinks=nlinks, zone=[0] * 9, data=b'', children=[])
        return ino

    def write_data(self, ino, data):
        """Lay out file data in zones: 7 direct, 1 indirect, 1 double."""
        node = self.inodes[ino]
        node['size'] = len(data)
        nblk = (len(data) + BLOCK - 1) // BLOCK
        zones = []
        for i in range(nblk):
            z = self.alloc_zone()
            chunk = data[i * BLOCK:(i + 1) * BLOCK]
            self.img[z * BLOCK:z * BLOCK + len(chunk)] = chunk
            zones.append(z)
        node['zone'][:min(7, nblk)] = zones[:7]
        rest = zones[7:]
        if rest:
            ind = self.alloc_zone()
            node['zone'][7] = ind
            first, rest = rest[:512], rest[512:]
            struct.pack_into('<%dH' % len(first), self.img, ind * BLOCK, *first)
        if rest:
            dbl = self.alloc_zone()
            node['zone'][8] = dbl
            for j in range(0, len(rest), 512):
                sub = self.alloc_zone()
                part = rest[j:j + 512]
                struct.pack_into('<H', self.img, dbl * BLOCK + (j // 512) * 2, sub)
                struct.pack_into('<%dH' % len(part), self.img, sub * BLOCK, *part)

    # -- tree --------------------------------------------------------------
    def build(self, entries):
        self.root = self.new_inode(S_IFDIR | 0o755, nlinks=2)
        self.paths = {'/': self.root}
        self.inodes[self.root]['parent'] = self.root
        for kind, path, args in entries:
            parent_path, name = os.path.split(path.rstrip('/'))
            if len(name.encode()) > 14:
                raise SystemExit('name too long for minix v1: ' + name)
            parent = self.paths[parent_path or '/']
            if kind == 'dir':
                mode = int(args[0], 8) if args else 0o755
                ino = self.new_inode(S_IFDIR | mode, nlinks=2)
                self.inodes[ino]['parent'] = parent
                self.inodes[parent]['nlinks'] += 1
            elif kind == 'file':
                mode = int(args[1], 8) if len(args) > 1 else 0o644
                ino = self.new_inode(S_IFREG | mode)
                self.inodes[ino]['data'] = open(args[0], 'rb').read()
            elif kind in ('chr', 'blk'):
                mode = int(args[2], 8) if len(args) > 2 else 0o666
                ino = self.new_inode((S_IFCHR if kind == 'chr' else S_IFBLK) | mode)
                self.inodes[ino]['zone'][0] = (int(args[0]) << 8) | int(args[1])
            else:
                raise SystemExit('bad spec kind ' + kind)
            self.paths[path] = ino
            self.inodes[parent]['children'].append((name, ino))
        # directory contents, then file data
        for ino, node in sorted(self.inodes.items()):
            if node['mode'] & 0o170000 == S_IFDIR:
                ents = [('.', ino), ('..', node['parent'])] + node['children']
                node['data'] = b''.join(struct.pack('<H14s', i, n.encode()) for n, i in ents)
        for ino, node in sorted(self.inodes.items()):
            if node['data']:
                self.write_data(ino, node['data'])

    # -- metadata ----------------------------------------------------------
    def finish(self):
        struct.pack_into('<HHHHHHIH', self.img, 1 * BLOCK,
                         self.ninodes, self.nblocks, self.imap_blocks, self.zmap_blocks,
                         self.firstdata, 0, (7 + 512 + 512 * 512) * BLOCK, 0x137F)
        imap = 2 * BLOCK
        zmap = (2 + self.imap_blocks) * BLOCK

        def setbit(base, n):
            self.img[base + n // 8] |= 1 << (n % 8)
        # bit 0 reserved in both maps; unused tail bits marked in-use
        for n in range(0, self.next_ino):
            setbit(imap, n)
        for n in range(self.ninodes + 1, self.imap_blocks * BLOCK * 8):
            setbit(imap, n)
        setbit(zmap, 0)
        for z in range(self.firstdata, self.next_zone):
            setbit(zmap, z - self.firstdata + 1)
        for n in range(self.nblocks - self.firstdata + 1, self.zmap_blocks * BLOCK * 8):
            setbit(zmap, n)
        itab = (2 + self.imap_blocks + self.zmap_blocks) * BLOCK
        for ino, nd in self.inodes.items():
            struct.pack_into('<HHIIBB9H', self.img, itab + (ino - 1) * 32,
                             nd['mode'], nd['uid'], nd['size'], nd['time'], nd['gid'],
                             nd['nlinks'], *nd['zone'])
        return bytes(self.img)


def chs(lba, heads, secs):
    c = lba // (heads * secs)
    h = (lba // secs) % heads
    s = lba % secs + 1
    return bytes([h, ((c >> 2) & 0xc0) | s, c & 0xff])


def main():
    out, cyls, heads, secs, spec = sys.argv[1], *map(int, sys.argv[2:5]), sys.argv[5]
    total = cyls * heads * secs
    start = secs                        # cylinder 0, head 1
    nsect = total - start
    nblocks = nsect // 2
    entries = []
    for line in open(spec):
        line = line.split('#', 1)[0].split()
        if line:
            entries.append((line[0], line[1], line[2:]))
    fs = MinixFS(nblocks)
    fs.build(entries)
    part = fs.finish()
    mbr = bytearray(512)
    entry = bytes([0x80]) + chs(start, heads, secs) + bytes([0x81]) + \
        chs(total - 1, heads, secs) + struct.pack('<II', start, nsect)
    mbr[0x1BE:0x1BE + 16] = entry
    mbr[510:512] = b'\x55\xaa'
    with open(out, 'wb') as f:
        f.write(mbr)
        f.write(bytes((start - 1) * 512))
        f.write(part)
        f.write(bytes(total * 512 - f.tell()))
    print('%s: %d cyl x %d heads x %d sec, minix fs %d blocks, %d inodes used, %d zones used'
          % (out, cyls, heads, secs, nblocks, fs.next_ino - 1, fs.next_zone - fs.firstdata))


if __name__ == '__main__':
    main()
