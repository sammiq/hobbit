#!/usr/bin/env python3
"""Make the port's data from your own copy of a Mac game disk.

  extract_mac.py DISK_IMAGE [OUTDIR]       (OUTDIR defaults to data)

DISK_IMAGE is the 800K Mac floppy as a raw HFS volume (a .dsk / .img / .hfs file;
a DiskCopy 4.2 image is accepted too). The games it knows:
  The Hobbit 1.1                        -> OUTDIR/hobbit
  The Fellowship of the Ring, parts 1, 2 -> OUTDIR/fellowship1, OUTDIR/fellowship2
For each game on the disk it writes, in the game's folder:
  game.data                             the application's data fork (database,
                                        title screen, pictures)
  CODE_1.bin, CODE_2.bin, CODE_256.bin, CODE_257.bin
                                        resources from its resource fork
Only the Python standard library is needed.
"""
import os, struct, sys

NEED = [(b'CODE', 1), (b'CODE', 2), (b'CODE', 256), (b'CODE', 257)]
# each application's signature resource (its creator code)
GAMES = {b'HOBB': 'hobbit', b'FOR1': 'fellowship1', b'FOR2': 'fellowship2', b'LOR2': 'shadows'}
OTHERS = {b'LOR3': 'Crack of Doom'}


def volume(raw):
    """the HFS volume inside the file"""
    if raw[1024:1026] == b'BD':
        return raw
    # DiskCopy 4.2: an 84-byte header, then the data
    if len(raw) > 84 and raw[0x52:0x54] == b'\x01\x00' and raw[84 + 1024:84 + 1026] == b'BD':
        return raw[84:]
    raise SystemExit('not an HFS disk image (no volume signature)')


class HFS:
    def __init__(self, d):
        self.d = d
        mdb = d[1024:1024 + 162]
        self.block = struct.unpack_from('>I', mdb, 0x14)[0]      # allocation block size
        self.first = struct.unpack_from('>H', mdb, 0x1C)[0]      # first block, in sectors
        self.cat_extents = self.extents(mdb, 0x96)
        self.cat = self.fork(self.cat_extents, struct.unpack_from('>I', mdb, 0x92)[0])

    @staticmethod
    def extents(b, off):
        return [struct.unpack_from('>HH', b, off + 4 * i) for i in range(3)]

    def fork(self, extents, length):
        out = bytearray()
        for start, count in extents:
            if count:
                a = self.first * 512 + start * self.block
                out += self.d[a:a + count * self.block]
        if len(out) < length:
            raise SystemExit('a file is fragmented beyond its first three extents; '
                             'this simple reader does not follow the extents overflow file')
        return bytes(out[:length])

    def files(self):
        """(name, type, creator, data fork, resource fork) for every file"""
        cat = self.cat
        node_size = struct.unpack_from('>H', cat, 14 + 18)[0]
        node = struct.unpack_from('>I', cat, 14 + 10)[0]          # first leaf
        while node:
            n = cat[node * node_size:(node + 1) * node_size]
            flink, _, kind, _, nrecs = struct.unpack_from('>IIbBH', n, 0)
            if kind == -1:                                         # a leaf node
                for i in range(nrecs):
                    off = struct.unpack_from('>H', n, node_size - 2 * (i + 1))[0]
                    klen = n[off]
                    name = n[off + 7:off + 7 + n[off + 6]].decode('mac_roman')
                    rec = off + 1 + klen
                    rec += rec & 1
                    if n[rec] == 2:                                # a file record
                        ftype, creator = n[rec + 4:rec + 8], n[rec + 8:rec + 12]
                        dlen = struct.unpack_from('>I', n, rec + 26)[0]
                        rlen = struct.unpack_from('>I', n, rec + 36)[0]
                        yield (name, ftype, creator,
                               lambda r=rec, l=dlen, nn=n: self.fork(self.extents(nn, r + 74), l),
                               lambda r=rec, l=rlen, nn=n: self.fork(self.extents(nn, r + 86), l))
            node = flink


def resources(fork):
    """{(type, id): data} from a resource fork"""
    doff, moff = struct.unpack_from('>II', fork, 0)
    m = fork[moff:]
    tlo = struct.unpack_from('>H', m, 24)[0]
    out = {}
    for i in range(struct.unpack_from('>H', m, tlo)[0] + 1):
        typ, cnt, rlo = struct.unpack_from('>4sHH', m, tlo + 2 + 8 * i)
        for j in range(cnt + 1):
            rid, _, attr_off = struct.unpack_from('>hHI', m, tlo + rlo + 12 * j)
            a = doff + (attr_off & 0xFFFFFF)
            out[typ, rid] = fork[a + 4:a + 4 + struct.unpack_from('>I', fork, a)[0]]
    return out


def main():
    if len(sys.argv) < 2:
        raise SystemExit(__doc__)
    out = sys.argv[2] if len(sys.argv) > 2 else 'data'
    hfs = HFS(volume(open(sys.argv[1], 'rb').read()))
    found = 0
    for name, ftype, creator, data, rsrc in hfs.files():
        if ftype != b'APPL':
            continue
        if creator in OTHERS:
            print('"%s": %s is not supported (yet)' % (name, OTHERS[creator]))
            continue
        res = resources(rsrc())
        if creator not in GAMES or not all(k in res for k in NEED):
            continue
        d = os.path.join(out, GAMES[creator])
        os.makedirs(d, exist_ok=True)
        open(os.path.join(d, 'game.data'), 'wb').write(data())
        for typ, rid in NEED:
            open(os.path.join(d, '%s_%d.bin' % (typ.decode(), rid)), 'wb').write(res[typ, rid])
        print('"%s": wrote game.data and the CODE resources to %s' % (name, d))
        found += 1
    if not found:
        raise SystemExit('no game this port knows was found on this disk')


if __name__ == '__main__':
    main()
