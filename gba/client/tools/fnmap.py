#!/usr/bin/env python3
"""First-pass function map of client_main.bin (load 0x02025800).

Seeds: Thumb BL targets and BX/function-pointer constants (odd = Thumb, even = ARM) found
anywhere in the image, plus the ARM entry. A function's extent is up to the next seed or the
data after its last return. Prints address, mode, size and the seed reason; candidates only.
usage: fnmap.py client_main.bin
"""
import struct, sys
from capstone import Cs, CS_ARCH_ARM, CS_MODE_ARM, CS_MODE_THUMB

BASE = 0x02025800
b = open(sys.argv[1], "rb").read()
END = BASE + len(b)
seeds = {BASE + 0xC0: ("arm", "entry")}

# Thumb BL pairs: F000-F7FF then F800-FFFF
for o in range(0, len(b) - 3, 2):
    h1, h2 = struct.unpack_from("<HH", b, o)
    if h1 & 0xF800 == 0xF000 and h2 & 0xF800 == 0xF800:
        off = ((h1 & 0x7FF) << 12 | (h2 & 0x7FF) << 1)
        if off & 0x400000: off -= 0x800000
        t = BASE + o + 4 + off
        if BASE <= t < END and t % 2 == 0:
            seeds.setdefault(t, ("thumb", "bl"))
# word constants pointing into the image
for o in range(0, len(b) - 3, 4):
    v, = struct.unpack_from("<I", b, o)
    if BASE <= (v & ~1) < END:
        if v & 1:
            seeds.setdefault(v & ~1, ("thumb", "ptr"))
md = {"thumb": Cs(CS_ARCH_ARM, CS_MODE_THUMB), "arm": Cs(CS_ARCH_ARM, CS_MODE_ARM)}
addrs = sorted(seeds)
rows = []
for k, a in enumerate(addrs):
    mode, why = seeds[a]
    nxt = addrs[k + 1] if k + 1 < len(addrs) else END
    # extent: to the last return before nxt (pop {..pc} / bx lr / bx rN) then skip pool
    last = a
    for i in md[mode].disasm(b[a - BASE:nxt - BASE], a):
        if i.mnemonic in ("pop", "bx", "ldm", "ldmia") and ("pc" in i.op_str or i.mnemonic == "bx"):
            last = i.address + i.size
        if i.mnemonic in ("b", "b.w") and i.op_str.startswith("#"):
            pass
    rows.append((a, mode, nxt - a, last - a, why))
for a, mode, span, code, why in rows:
    print(f"{a:08X}\t{mode}\t{span:#x}\t{code:#x}\t{why}")
print(f"# {len(rows)} candidates; thumb {sum(r[1]=='thumb' for r in rows)}", file=sys.stderr)
