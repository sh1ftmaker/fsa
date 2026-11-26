#!/usr/bin/env python3
"""Extract the GBA client from the game's disc files (never committed).

client_thread.arc (RARC, uncompressed) -> client_thread.bin (multiboot image at
0x02000000; SHA-1 05025ac2...). Its crt0 (0x020000C0) runs BIOS LZ77UnCompWram on the
data at 0x02000268 into 0x02025800 and jumps there, so the program proper is that
unpacked image: written as client_main.bin (load address 0x02025800).

usage: extract.py <client_thread.arc> <outdir>
"""
import hashlib, struct, sys
from pathlib import Path

BIN_SHA1 = "05025ac26d3a3342163194be9b5e6f1a6533ff25"
MB_BASE, PACKED, UNPACKED = 0x02000000, 0x02000268, 0x02025800


def rarc_file(d, want):
    hdr = struct.unpack(">4sIIIIIII", d[:32])
    info = struct.unpack(">IIIIIIII", d[32:64])
    assert hdr[0] == b"RARC"
    data, fe, st = 0x20 + hdr[3], 0x20 + info[3], 0x20 + info[5]
    for i in range(info[2]):
        _, _, _, no, off, size, _ = struct.unpack(">HHHHIII", d[fe + i * 20:fe + i * 20 + 20])
        if d[st + no:d.index(b"\0", st + no)].decode() == want:
            return d[data + off:data + off + size]
    raise SystemExit(f"{want} not in archive")


def lz77(src):
    """GBA BIOS LZ77 (type 0x10): header u32 = size << 8 | 0x10."""
    assert src[0] == 0x10, hex(src[0])
    size = int.from_bytes(src[1:4], "little")
    out, i = bytearray(), 4
    while len(out) < size:
        flags = src[i]; i += 1
        for bit in range(8):
            if len(out) >= size:
                break
            if flags & (0x80 >> bit):
                n = (src[i] >> 4) + 3
                disp = ((src[i] & 0xF) << 8 | src[i + 1]) + 1
                i += 2
                for _ in range(n):
                    out.append(out[-disp])
            else:
                out.append(src[i]); i += 1
    return bytes(out), i


def main():
    arc, outdir = Path(sys.argv[1]), Path(sys.argv[2])
    outdir.mkdir(parents=True, exist_ok=True)
    b = rarc_file(arc.read_bytes(), "client_thread.bin")
    if hashlib.sha1(b).hexdigest() != BIN_SHA1:
        raise SystemExit("client_thread.bin: unexpected SHA-1")
    (outdir / "client_thread.bin").write_bytes(b)
    main_img, used = lz77(b[PACKED - MB_BASE:])
    (outdir / "client_main.bin").write_bytes(main_img)
    end = PACKED - MB_BASE + used
    print(f"client_thread.bin {len(b)} B; packed {used} B at {PACKED:#x} -> "
          f"client_main.bin {len(main_img)} B at {UNPACKED:#x}; bytes after the packed data: {len(b) - end}")


if __name__ == "__main__":
    main()
