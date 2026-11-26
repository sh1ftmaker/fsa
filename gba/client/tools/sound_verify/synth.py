"""A synthetic sound bank + random byte-code tracks, written into RAM (identically for both
builds) to drive instrument kinds / opcodes the real sound_data does not use."""
import random, struct, os

B = 0x02038000
BANK0 = 0x020331F0          # the real bank the sfx tracks use (sub-entry table)
SFX_SONG = 0x0203300C       # 16 u16 track offsets
BGM_SONG = 0x020333E4       # byte 0 = 6 tracks, u16 offsets at +2
DESC = 0x020300C4

class Mem:
    def __init__(self, base): self.base, self.b = base, bytearray()
    def here(self): return self.base + len(self.b)
    def put(self, data):
        a = self.here(); self.b += data
        while len(self.b) & 1: self.b += b"\0"
        return a

def build(seed):
    r = random.Random(seed)
    m = Mem(B)
    patches = []
    # ---- envelopes (offsets from BANK later)
    def env(pts):
        return m.put(b"".join(struct.pack("<Hh", t, l) for t, l in pts) + struct.pack("<Hh", 0xFFFF, 0))
    envs = [env([(1, 0x7FFF), (1, 0x2710), (15, 0)]),
            env([(2, 0x7FFF), (0x7FFF, 0x7FFF)]),
            env([(3, 0x3000), (20, 0x7FFF), (6, 0x1000), (30, 0)]),
            env([(1, 0x7FFF), (2, 0x4000), (200, 0x4000)]),
            env([(5, 0x7000), (4, 0x0800), (9, 0x7000), (12, 0)])]
    waves = [m.put(bytes(r.randrange(256) for _ in range(16))) for _ in range(3)]
    def auxtab(vals): return m.put(struct.pack("<H", len(vals)) + bytes(vals))
    auxes = [auxtab([0, 1, 2, 3, 2, 1]), auxtab([3, 3, 0]), auxtab([1]), auxtab([0, 2, 0, 2, 1, 3, 0, 1])]
    # ---- plain instruments (9 bytes: kind, flags, aux, env, release, baseKey, sweep)
    def inst(kind, flags, aux, e, rel, bk, sweep):
        return m.put(struct.pack("<BBHHBBB", kind, flags, aux, e - BANK0, rel, bk, sweep))
    plain = []
    for _ in range(14):
        kind = r.choice([1, 1, 2, 2, 4, 4] if os.environ.get('NOWAVE') else [1, 1, 2, 2, 3, 4, 4])
        flags = r.choice([0, 0, 1, 0x10, 0x11])
        if kind == 3:
            aux = waves[r.randrange(3)] - BANK0
            flags = flags & 0x11
        elif flags & 1:
            aux = r.choice(auxes) - BANK0
        else:
            aux = r.randrange(4) if kind != 4 else r.randrange(2)
        plain.append(inst(kind, flags, aux, r.choice(envs), r.choice([0, 0x20, 0x40, 0xA0, 0xE0, 0x60]),
                          r.choice([0x30, 0x30, 0x2A, 0x38]), r.choice([0x08, 0x00, 0x15, 0x08, 0x08])))
    # ---- multi entries
    drum_tab = m.put(b"".join(struct.pack("<HBB", plain[r.randrange(len(plain))] - BANK0, r.choice([0x00, 0x20, 0x40, 0x60, 0x7F]), 0)
                              for _ in range(256)))
    key_tab = m.put(b"".join(struct.pack("<H", r.randrange(4)) for _ in range(256)))
    range_tab = m.put(b"".join(struct.pack("<BBH", mk, 0, plain[r.randrange(len(plain))] - BANK0) for mk in (20, 36, 50, 0xFF)))
    ent10 = m.put(struct.pack("<BBHB", 0x10, 0, drum_tab - BANK0, r.choice([0, 0x10, 0x18])) + b"\0")
    ent11 = m.put(struct.pack("<BBH", 0x11, 0, key_tab - BANK0) + b"\0\0\0\0")
    ent12 = m.put(struct.pack("<BBH", 0x12, 0, range_tab - BANK0) + b"\0\0\0\0")
    # type-3 instrument needs ent+2 = wave: done via aux for plain wave entries
    subs = plain[:11] + [ent10, ent11, ent12] + plain[11:13]
    # ---- bank table of 16 sub entries, and an insts table pointing everything at it
    bank_tab = m.put(b"".join(struct.pack("<H", a - BANK0) for a in subs[:16]) )
    # the instrument lookup does bank + u16[bank + sub*2]; our table must sit at the bank base: put it
    # at BANK0 itself (patch the real table) instead of relocating
    patches.append((BANK0, b"".join(struct.pack("<H", a - BANK0) for a in subs[:16])))
    # ---- tracks
    def varlen(v): return bytes([v]) if v < 0x80 else bytes([0x80 | (v >> 8), v & 0xFF])
    class Code:
        def __init__(self, base, songbase): self.base, self.songbase, self.b = base, songbase, bytearray()
        def off(self): return self.base + len(self.b) - self.songbase
    def gen_track(mode, base, songbase, subs_addr=None, nops=None, loop=False, depth=0):
        c = Code(base, songbase)
        b = c.b
        n = nops or r.randrange(6, 22)
        start = c.off()
        for _ in range(n):
            op = r.random()
            if op < 0.38:     # note, new length/vel
                key = r.randrange(0, 0x60)
                b += bytes([0x60 + key]) + varlen(r.choice([1, 2, 3, 5, 8, 20, 0x90])) + bytes([r.randrange(1, 0x80)])
                if r.random() < 0.3: b += bytes([r.randrange(0, 0x60)])     # note with remembered length/vel
            elif op < 0.52:   # wait
                if r.random() < 0.5: b += bytes([0xC1]) + varlen(r.choice([1, 2, 4, 7, 12]))
                else: b += bytes([0xC0])
            elif op < 0.58: b += bytes([0xC2, r.randrange(16)])
            elif op < 0.61: b += bytes([0xC3, r.randrange(0x80)])
            elif op < 0.63: b += bytes([0xC4, r.randrange(1, 16)])
            elif op < 0.66: b += bytes([r.choice([0xC5, 0xC6])])
            elif op < 0.68: b += bytes([0xC7, r.randrange(2)])
            elif op < 0.70: b += bytes([r.choice([0xC8, 0xC9])])
            elif op < 0.72: b += bytes([0xCA, r.randrange(256)])
            elif op < 0.75: b += bytes([0xE0, r.randrange(0x40, 0x100)])
            elif op < 0.78: b += bytes([0xE1, r.choice([0, 0x10, 0x30, 0x70, 0xE0, 0xA0, 0x80])])
            elif op < 0.79: b += bytes([0xE2, r.choice([1, 2, 4, 12])])
            elif op < 0.80: b += bytes([0xE3, r.randrange(256)])
            elif op < 0.81: b += bytes([0xE4]) + varlen(r.choice([100, 150, 200, 0x100]))
            elif op < 0.83: b += bytes([0xE5, r.choice([0, 3, 10])])
            elif op < 0.85: b += bytes([0xE6, r.choice([0x10, 0x22, 0x60])])
            elif op < 0.87: b += bytes([0xE7, r.choice([0, 0x10, 0x40, 0x80])])
            elif op < 0.88: b += bytes([0xE8])
            elif op < 0.90: b += bytes([0xE9, r.choice([0, 1, 2, 12, 0xFE, 0xF4])])
            elif op < 0.92: b += bytes([0xEA, r.choice([0x80, 0x40, 0xC0])])
            elif op < 0.97:   # glide
                fl = r.randrange(8) | (r.choice([0, 1]) * 0 )
                fl = r.randrange(16)
                b += bytes([0xD0 | fl, r.randrange(0, 0x40), r.randrange(1, 0xF0)]) + (bytes([r.randrange(8)]) if fl & 1 else b"")
                b += bytes([0x60 + r.randrange(0x60)]) + varlen(r.choice([3, 8])) + bytes([0x70])
            else: b += bytes([0xC1, 2])
        return c, start
    return m, patches, gen_track, r, plain, subs

def make_patches(seed):
    """returns [(addr, bytes)] for a synthetic bank and tracks"""
    m, patches, gen_track, r, plain, subs = build(seed)
    # tracks need memory too: reuse the same Mem
    def emit(code, c): return m.put(bytes(c.b))
    pl = []
    # sfx tracks: mode 1 (tie-wait on), end with FF; some call a subroutine / spawn a sibling
    offs = []
    sub_c, _ = gen_track(1, 0, 0, nops=6)
    sub_c.b += bytes([0xFF])
    sub_addr = m.put(bytes(sub_c.b))
    spawn_target = None
    code_addrs = []
    for i in range(16):
        c, start = gen_track(1, m.here(), SFX_SONG)
        # c.base was computed from m.here() before put; jumps are not used in sfx (relative offsets): add call/spawn
        if r.random() < 0.3:
            c.b += bytes([0xF4]) + struct.pack("<H", sub_addr - SFX_SONG)
        if r.random() < 0.25 and spawn_target:
            c.b += bytes([0xF8, r.randrange(1, 4)]) + struct.pack("<H", spawn_target - SFX_SONG)
        if r.random() < 0.15:     # a jump that skips a few bytes
            tgt = m.here() + len(c.b) + 3
            c.b += bytes([0xF0]) + struct.pack("<H", tgt - SFX_SONG)
        c.b += bytes([0xFF])
        a = m.put(bytes(c.b))
        code_addrs.append(a)
        if i == 2: spawn_target = a
        offs.append(a - SFX_SONG)
    patches.append((SFX_SONG, b"".join(struct.pack("<H", o) for o in offs)))
    # bgm tracks: mode 0, loop forever with a wait inside
    boffs = []
    for i in range(6):
        c, start = gen_track(0, m.here(), BGM_SONG, nops=r.randrange(10, 24))
        c.b += bytes([0xC1, r.choice([2, 5, 9])])
        c.b += bytes([0xF0]) + struct.pack("<H", (m.here()) - BGM_SONG)     # loop to the track start
        a = m.put(bytes(c.b))
        boffs.append(a - BGM_SONG)
    patches.append((BGM_SONG + 2, b"".join(struct.pack("<H", o) for o in boffs)))
    # my insts table: not needed (the real bank table was patched in place); the data blob itself
    patches.append((B, bytes(m.b)))
    assert len(m.b) < 0x4000, len(m.b)
    return patches
