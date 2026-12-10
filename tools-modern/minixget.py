"""Read-only Minix v1 filesystem tool: list the tree or extract one file.
usage: minixget.py IMG [OFFSET_BYTES] [extract PATH OUT]"""
import struct, sys

img = open(sys.argv[1], 'rb').read()
off = int(sys.argv[2]) if len(sys.argv) > 2 else 0
B = 1024
sb = img[off + B: off + 2 * B]
ninodes, nzones, imap_blocks, zmap_blocks, firstdata, log_zs, maxsize, magic = struct.unpack('<HHHHHHIH', sb[:18])
assert magic == 0x137F, hex(magic)
itab = off + (2 + imap_blocks + zmap_blocks) * B


def inode(n):
    p = itab + (n - 1) * 32
    mode, uid, size, mtime, gid, nl = struct.unpack('<HHIIBB', img[p:p + 14])
    zones = struct.unpack('<9H', img[p + 14:p + 32])
    return mode, uid, size, mtime, zones


def blk(z):
    return img[off + z * B: off + (z + 1) * B]


def data(n):
    mode, uid, size, mtime, z = inode(n)
    zs = list(z[:7])
    if z[7]:
        zs += struct.unpack('<512H', blk(z[7]))
    if z[8]:
        for i in struct.unpack('<512H', blk(z[8])):
            if i:
                zs += struct.unpack('<512H', blk(i))
    out = b''.join(blk(x) if x else b'\0' * B for x in zs[:(size + B - 1) // B])
    return out[:size]


def entries(n):
    d = data(n)
    for i in range(0, len(d), 16):
        ino = struct.unpack('<H', d[i:i + 2])[0]
        if ino:
            yield d[i + 2:i + 16].rstrip(b'\0').decode('latin1'), ino


def walk(n, path):
    for name, ino in entries(n):
        if name in ('.', '..'):
            continue
        mode, uid, size, mtime, _ = inode(ino)
        print('%06o %8d %s/%s' % (mode, size, path, name))
        if mode & 0o170000 == 0o040000:
            walk(ino, path + '/' + name)


def lookup(path):
    n = 1
    for part in path.strip('/').split('/'):
        n = dict(entries(n))[part]
    return n


if len(sys.argv) > 3 and sys.argv[3] == 'extract':
    open(sys.argv[5], 'wb').write(data(lookup(sys.argv[4])))
else:
    walk(1, '')
