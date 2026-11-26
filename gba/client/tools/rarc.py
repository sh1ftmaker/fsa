#!/usr/bin/env python3
"""Minimal reader for the game's RARC archives (and Yaz0-wrapped ones), enough for the
harness to pull the files the GameCube sends the GBA straight from the disc at run time.
Nothing extracted is written anywhere.

usage: rarc.py ARCHIVE [NAME]   (lists the files, or prints NAME's size and first bytes)
"""
import struct, sys

def yaz0(data):
    """Yaz0 decompression (the 'SZS' format: 16-byte header, then groups of 8 chunks)."""
    assert data[:4] == b"Yaz0"
    size = struct.unpack_from(">I", data, 4)[0]
    out = bytearray(); i = 16
    while len(out) < size:
        code = data[i]; i += 1
        for bit in range(8):
            if len(out) >= size: break
            if code & (0x80 >> bit):
                out.append(data[i]); i += 1
            else:
                b1, b2 = data[i], data[i + 1]; i += 2
                dist = ((b1 & 0xF) << 8 | b2) + 1
                n = b1 >> 4
                if n == 0: n = data[i] + 0x12; i += 1
                else: n += 2
                for _ in range(n): out.append(out[-dist])
    return bytes(out)

class Rarc:
    def __init__(self, path):
        d = open(path, "rb").read()
        if d[:4] == b"Yaz0": d = yaz0(d)
        assert d[:4] == b"RARC", path
        self.d = d
        data_off = struct.unpack_from(">I", d, 0x0C)[0] + 0x20
        nnodes, node_off, nent, ent_off, _strsz, str_off = struct.unpack_from(">6I", d, 0x20)
        node_off += 0x20; ent_off += 0x20; str_off += 0x20
        def name(o): return d[str_off + o:d.index(b"\0", str_off + o)].decode("latin-1")
        self.files = {}
        for k in range(nent):
            e = ent_off + k * 0x14
            fid, _h, typ, _p, noff, doff, size = struct.unpack_from(">HHBBHII", d, e)
            if typ & 0x02: continue                       # directory (and . / ..)
            self.files[name(noff)] = (data_off + doff, size)
    def names(self): return list(self.files)
    def get(self, name):
        o, n = self.files[name]; return self.d[o:o + n]

if __name__ == "__main__":
    a = Rarc(sys.argv[1])
    if len(sys.argv) > 2:
        b = a.get(sys.argv[2]); print(len(b), b[:16].hex())
    else:
        for n in a.names(): print(n, a.files[n][1])
