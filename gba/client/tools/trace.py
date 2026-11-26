#!/usr/bin/env python3
"""Recursive-descent map of client_main.bin (load 0x02025800): functions, code, literal
pools, switch tables, data. Thumb unless reached by an even BX/pointer from ARM code.

Follows branches inside a function; BL targets and odd code pointers start new functions;
agbcc switches (`ldr rT, =table; add; ldr; mov pc, rX`) are read as tables of absolute
targets. Writes a TSV (addr, mode, size, kind) and prints a summary.
usage: trace.py client_main.bin out.tsv
"""
import struct, sys
from capstone import Cs, CS_ARCH_ARM, CS_MODE_ARM, CS_MODE_THUMB
from capstone.arm import ARM_OP_IMM, ARM_OP_MEM, ARM_REG_PC

BASE = 0x02025800
img = open(sys.argv[1], "rb").read()
END = BASE + len(img)
CODE_END = 0x0202F3EE   # memcpy ends here; tables, strings and assets follow (see README)
LIB_START = 0x0202EDB0  # the unreferenced ARM mixer loops, then SWI wrappers, libgcc, memcpy
cs = {m: Cs(CS_ARCH_ARM, f) for m, f in (("thumb", CS_MODE_THUMB), ("arm", CS_MODE_ARM))}
for c in cs.values(): c.detail = True

def u32(a): return struct.unpack_from("<I", img, a - BASE)[0]
def inimg(a): return BASE <= a < END
def incode(a): return BASE + 0xC0 <= a < CODE_END

funcs = {}            # addr -> mode
owner = {}            # byte addr -> (func, kind) kind in code/pool/table
todo = [(BASE + 0xC0, "arm")]

def one(addr, mode):
    for i in cs[mode].disasm(img[addr - BASE:addr - BASE + 4], addr):
        return i
    return None

def is_push_lr(a):
    i = one(a, "thumb")
    return i is not None and i.mnemonic == "push" and "lr" in i.op_str

def walk(f, mode):
    blocks, seen = [f], set()
    while blocks:
        a = blocks.pop()
        while inimg(a) and a not in seen:
            i = one(a, mode)
            if i is None: break
            seen.add(a)
            for k in range(i.size): owner[a + k] = (f, "code")
            m, ops = i.mnemonic, i.operands
            nxt = a + i.size
            # literal loads
            if m.startswith("ldr") and len(ops) == 2 and ops[1].type == ARM_OP_MEM and ops[1].mem.base == ARM_REG_PC:
                lit = ((a + (4 if mode == "thumb" else 8)) & ~3) + ops[1].mem.disp
                if inimg(lit):
                    for k in range(4): owner.setdefault(lit + k, (f, "pool"))
                    v = u32(lit)
                    if incode(v & ~1) and (v & 1):
                        todo.append((v & ~1, "thumb"))
            if m == "bl" and mode == "thumb" and ops and ops[0].type == ARM_OP_IMM \
                    and f < ops[0].imm < min(next_push(f), LIB_START) and not is_push_lr(ops[0].imm) \
                    and abs(ops[0].imm - a) >= 0x800:
                # agbcc's long branch: `bl` to a label of the same function beyond `b` range (no return)
                blocks.append(ops[0].imm); break
            if m == "bl" or m == "blx":
                if ops and ops[0].type == ARM_OP_IMM:
                    todo.append((ops[0].imm, "arm" if m == "blx" else mode))
                a = nxt; continue
            if m in ("b", "b.w") or (m.startswith("b") and len(m) == 3 and m not in ("bic", "bkpt")):
                if ops and ops[0].type == ARM_OP_IMM:
                    blocks.append(ops[0].imm)
                    if m in ("b", "b.w") or (mode == "arm" and i.cc == 14):
                        break
                    a = nxt; continue
            if m == "bx":
                break
            if m == "pop" and "pc" in i.op_str: break
            if mode == "arm" and m.startswith("ldm") and "pc" in i.op_str: break
            if m == "mov" and i.op_str.startswith("pc"):
                # agbcc switch: the table is the literal of the closest preceding pc-relative ldr
                for back in range(2, 24, 2):
                    j = one(a - back, mode)
                    if j and j.mnemonic == "ldr" and j.operands[1].type == ARM_OP_MEM and j.operands[1].mem.base == ARM_REG_PC:
                        lit = ((a - back + 4) & ~3) + j.operands[1].mem.disp
                        t = u32(lit)
                        if inimg(t):
                            n = 0
                            while inimg(t + 4 * n) and inimg(u32(t + 4 * n)) and u32(t + 4 * n) % 2 == 0 and abs(u32(t + 4 * n) - a) < 0x4000:
                                for k in range(4): owner[t + 4 * n + k] = (f, "table")
                                blocks.append(u32(t + 4 * n)); n += 1
                        break
                break
            a = nxt

PUSHES = sorted(a for a in range(BASE + 0xC0, CODE_END, 2) if is_push_lr(a))
def next_push(f):
    import bisect
    i = bisect.bisect_right(PUSHES, f)
    return PUSHES[i] if i < len(PUSHES) else CODE_END

why = {BASE + 0xC0: "entry"}
def drain(reason):
    while todo:
        a, mode = todo.pop()
        if not incode(a) or a in funcs: continue
        if a in owner and owner[a][1] == "code" and owner[a][0] != a: continue  # inside another function
        funcs[a] = mode; why.setdefault(a, reason)
        walk(a, mode)


drain("reached")
# the IRQ handler: crt0 stores `add r0, pc, #0x18` (0x020258FC) to the IRQ vector
todo.append((0x020258FC, "arm")); drain("irq vector")
# three ARM routines (a sample mixer's inner loops) between the Thumb code and the libgcc
# helpers; nothing references them (dead code linked in with the sound library)
for a in (0x0202EDB0, 0x0202EED0, 0x0202EFC8): todo.append((a, "arm"))
drain("ARM, unreferenced")
# the code-pointer tables in data: three handlers at 0x0202FCF4, the IRQ table (9) copied
# to IWRAM by the init, four handlers at 0x02030140
for t, n in ((0x0202FCF4, 3), (0x0202FD00, 9), (0x02030140, 4)):
    for k in range(n): todo.append((u32(t + 4 * k) & ~1, "thumb"))
drain("data pointer")
for rnd in range(6):
    before = len(funcs)
    # odd pointers anywhere in data (state / callback tables)
    for o in range(0, len(img) - 3, 4):
        a = BASE + o
        if a in owner: continue
        v = u32(a)
        if v & 1 and incode(v & ~1) and (v & ~1) not in owner and is_push_lr(v & ~1):
            todo.append((v & ~1, "thumb"))
    drain("data pointer")
    # push {.., lr} prologues in unowned bytes, halfword-aligned
    for o in range(0, CODE_END - BASE - 1, 2):
        a = BASE + o
        if a not in owner and (a - 2) not in owner or a in owner: 
            if a in owner: continue
        if a not in owner and is_push_lr(a):
            todo.append((a, "thumb")); drain("prologue only (no reference found)")
    if len(funcs) == before: break

# sizes: from each function to the last byte it owns (code/pool/table), contiguous
rows = []
byf = {}
for k, (g, kind) in owner.items(): byf.setdefault(g, []).append(k)
for f in sorted(funcs):
    if f not in byf:
        print(f"no code decoded at {f:08X} ({funcs[f]})", file=sys.stderr); continue
    last = max(byf[f])
    code = sum(1 for k, (g, kind) in owner.items() if g == f and kind == "code")
    rows.append((f, funcs[f], last + 1 - f, code))
covered = len(owner)
# data regions inside functions (pools, switch tables) for disasm.py
with open(sys.argv[2] + ".regions", "w") as out:
    run = None
    for a in sorted(owner):
        f, kind = owner[a]
        if kind == "code": continue
        if run and run[1] == a and run[2] == kind: run[1] = a + 1; continue
        if run: out.write(f"{run[0]:08X}\t{run[1]-run[0]:#x}\t{run[2]}\n")
        run = [a, a + 1, kind]
    if run: out.write(f"{run[0]:08X}\t{run[1]-run[0]:#x}\t{run[2]}\n")
with open(sys.argv[2], "w") as out:
    out.write("addr\tmode\tsize\tcode_bytes\tseed\n")
    for f, m, s, c in rows: out.write(f"{f:08X}\t{m}\t{s:#x}\t{c}\t{why.get(f, '')}\n")
code = sum(1 for v in owner.values() if v[1] == "code")
print(f"{len(rows)} functions (thumb {sum(r[1]=='thumb' for r in rows)}, arm {sum(r[1]=='arm' for r in rows)}); "
      f"code {code} B, pools/tables {covered - code} B, unowned {len(img) - covered} B of {len(img)}")
# unowned ranges
runs, s = [], None
for o in range(len(img)):
    a = BASE + o
    if a not in owner:
        if s is None: s = a
    elif s is not None:
        runs.append((s, a)); s = None
if s is not None: runs.append((s, END))
big = [(x, y) for x, y in runs if y - x >= 64]
print("unowned runs >= 64 B:", ", ".join(f"{x:08X}-{y:08X} ({y-x})" for x, y in big[:30]))
