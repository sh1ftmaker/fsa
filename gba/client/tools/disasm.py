#!/usr/bin/env python3
"""Annotated listing of client_main.bin, one block per function, for decompiling.

Reads the function map (symbols.txt if given, else trace.py's TSV), disassembles each
function's bytes with capstone, and annotates: branch labels, `bl` targets by name,
literal-pool values (with names for functions/IO registers), callers of each function.
usage: disasm.py client_main.bin map.(txt|tsv) out.s [ADDR ...]
"""
import struct, sys, re
from capstone import Cs, CS_ARCH_ARM, CS_MODE_ARM, CS_MODE_THUMB
from capstone.arm import ARM_OP_IMM, ARM_OP_MEM, ARM_REG_PC

BASE = 0x02025800
IO = {0x000: "DISPCNT", 0x004: "DISPSTAT", 0x006: "VCOUNT", 0x008: "BG0CNT", 0x00A: "BG1CNT",
      0x00C: "BG2CNT", 0x00E: "BG3CNT", 0x010: "BG0HOFS", 0x012: "BG0VOFS", 0x014: "BG1HOFS",
      0x016: "BG1VOFS", 0x018: "BG2HOFS", 0x01A: "BG2VOFS", 0x01C: "BG3HOFS", 0x01E: "BG3VOFS",
      0x040: "WIN0H", 0x044: "WIN0V", 0x048: "WININ", 0x04A: "WINOUT", 0x04C: "MOSAIC",
      0x050: "BLDCNT", 0x052: "BLDALPHA", 0x054: "BLDY", 0x060: "SOUND1CNT_L", 0x080: "SOUNDCNT_L",
      0x082: "SOUNDCNT_H", 0x084: "SOUNDCNT_X", 0x0A0: "FIFO_A", 0x0A4: "FIFO_B",
      0x0B0: "DMA0SAD", 0x0BC: "DMA1SAD", 0x0C8: "DMA2SAD", 0x0D4: "DMA3SAD", 0x0D8: "DMA3DAD",
      0x0DC: "DMA3CNT", 0x0C6: "DMA1CNT_H", 0x0D2: "DMA2CNT_H", 0x0DE: "DMA3CNT_H",
      0x100: "TM0CNT", 0x102: "TM0CNT_H", 0x104: "TM1CNT", 0x106: "TM1CNT_H", 0x108: "TM2CNT",
      0x10C: "TM3CNT", 0x120: "SIODATA32", 0x128: "SIOCNT", 0x12A: "SIODATA8", 0x130: "KEYINPUT",
      0x132: "KEYCNT", 0x134: "RCNT", 0x140: "JOYCNT", 0x150: "JOY_RECV", 0x152: "JOY_RECV_H",
      0x154: "JOY_TRANS", 0x156: "JOY_TRANS_H", 0x158: "JOYSTAT", 0x200: "IE", 0x202: "IF",
      0x204: "WAITCNT", 0x208: "IME"}

def load_map(path):
    syms = {}
    for line in open(path):
        if line.startswith(("#", "addr")) or not line.strip(): continue
        p = line.split()
        if path.endswith(".tsv"):
            a, mode, size = int(p[0], 16), p[1], int(p[2], 16); name = f"fn_{a:08X}"
        else:
            a, size, mode, name = int(p[0], 16), int(p[1], 16), p[2], p[3]
        syms[a] = (size, mode, name)
    return syms

def main():
    img = open(sys.argv[1], "rb").read()
    syms = load_map(sys.argv[2])
    only = {int(x, 16) for x in sys.argv[4:]}
    datab = {}   # byte -> kind, from trace.py's .regions (pools, switch tables)
    import os
    for cand in (sys.argv[2] + ".regions", os.path.join(os.path.dirname(sys.argv[1]), "trace.tsv.regions")):
        if os.path.exists(cand):
            for line in open(cand):
                a, n, k = line.split(); a = int(a, 16)
                for x in range(int(n, 16)): datab[a + x] = k
            break
    cs = {m: Cs(CS_ARCH_ARM, f) for m, f in (("thumb", CS_MODE_THUMB), ("arm", CS_MODE_ARM))}
    for c in cs.values(): c.detail = True
    u32 = lambda a: struct.unpack_from("<I", img, a - BASE)[0]
    inimg = lambda a: BASE <= a < BASE + len(img)
    def name(v):
        if (v & ~1) in syms: return syms[v & ~1][2]
        if 0x04000000 <= v < 0x04000400: return "REG_" + IO.get(v - 0x04000000, f"{v - 0x04000000:03X}")
        for a, (s, m, n) in syms.items():
            if a < v < a + s: return f"{n}+{v - a:#x}"
        return None
    # pass 1: decode, collect callers
    listing, callers = {}, {}
    for f, (size, mode, nm) in sorted(syms.items()):
        if only and f not in only and not sys.argv[3].endswith(".s"): pass
        out, off, pools = [], f, set()
        while off < f + size:
            if datab.get(off) == "table" or (off in datab and off % 4 == 0 and datab.get(off + 3)):
                pools.add(off)
            if off in pools:
                v = u32(off); n = name(v)
                if datab.get(off) == "table" and f <= v < f + size: n = f".L{v:08X}"
                out.append((off, f".word 0x{v:08X}" + (f"  @ {n}" if n else ""))); off += 4; continue
            ins = list(cs[mode].disasm(img[off - BASE:off - BASE + 4], off))
            if not ins or (mode == "thumb" and off & 1):
                out.append((off, f".hword 0x{struct.unpack_from('<H', img, off - BASE)[0]:04X}")); off += 2; continue
            i = ins[0]; txt = f"{i.mnemonic:7s} {i.op_str}"; ann = ""
            ops = i.operands
            if i.mnemonic.startswith("ldr") and len(ops) == 2 and ops[1].type == ARM_OP_MEM and ops[1].mem.base == ARM_REG_PC:
                lit = ((off + (4 if mode == "thumb" else 8)) & ~3) + ops[1].mem.disp
                if inimg(lit):
                    if f <= lit < f + size: pools.add(lit)
                    v = u32(lit); n = name(v)
                    ann = f"=0x{v:08X}" + (f" {n}" if n else "")
            elif i.mnemonic in ("bl", "blx") and ops and ops[0].type == ARM_OP_IMM:
                t = ops[0].imm
                if f <= t < f + size: ann = f"(long branch) .L{t:08X}"
                else:
                    ann = name(t) or f"?{t:08X}"; callers.setdefault(t, set()).add(f)
            elif i.mnemonic.startswith("b") and ops and ops[0].type == ARM_OP_IMM:
                ann = f".L{ops[0].imm:08X}"
            out.append((off, txt + (f"  @ {ann}" if ann else ""), i))
            off += i.size
        listing[f] = out
    # branch targets get labels
    with open(sys.argv[3], "w") as o:
        for f, out in listing.items():
            if only and f not in only: continue
            size, mode, nm = syms[f]
            cl = ", ".join(sorted(name(c) or hex(c) for c in callers.get(f, ())))
            o.write(f"\n@ ---- {nm}  {f:08X} size {size:#x} {mode}" + (f"  callers: {cl}" if cl else "") + "\n")
            targets = set(int(m, 16) for _, t, *_ in out for m in re.findall(r"\.L([0-9A-F]{8})", t))
            for a, t, *_ in out:
                if a in targets: o.write(f".L{a:08X}:\n")
                o.write(f"  {a:08X}  {t}\n")

if __name__ == "__main__":
    main()
