#!/usr/bin/env python3
"""GameCube-side input streams for harness.py: each is f(frame, state, last_key_word) ->
(record words or None, GBA keys). Record words are GBA-side (JOY_RECV) values: the
record's bytes b0..b3 of each transfer, little-endian.

What they cover (`harness.py cover`, 2026-11-26; of the 157 live functions): idle and keys
(kind 9 every frame; keys: every key pattern, the key word's CRC) run 58 functions, ~12 % of
the live code; boot (the 11-file boot set, Yaz0, ack 2) 68 / ~16 %; boot_resend (a lost file
end, resent after 60 frames) 63 / ~14 %; sound (boot set, then word 1's sound request
walking 0x11, 1..0x10, 0x12, 0x11) 110 / ~28 %; msg (boot set, kinds 9 / 13, messages of
kinds 10-12 with ack 3, one end lost and resent, 24- / 16- / 12-word records) 122 / ~39 %;
stage (boot set, a stage's BG characters and palette, boss OBJ characters, a room's two view
grids, 200 views) and view (the same, 600 views with every word-1 phase, the screen effects
1-3, overlay and sub-area flags, kind 14, a room change, keys) 130 / ~49 %. Never run by
any: the room-gimmick map builders fn_02029BF4 / fn_02029C94..fn_0202A124 and
fn_0202B15C (need a room with gimmicks), fn_0202ECC0, fn_02027DDC (the unused IRQ slots),
memcpy and intr_main (it runs from its IWRAM copy, so coverage does not see it).

The records follow what the GameCube builds (src/game/tu_80301CD0.cpp, cls_804AA8B8):
fillRecordHeader_803085A4 (header, word 1 by phase), fn_8030801C (kinds 9 / 13),
fn_80306A94 (kinds 5 / 14), fn_80307B58 (messages, 10-12) and the file queue of
fn_80304FB0 (kinds 6-8, fn_80303CE4 / fn_80303870 / fn_803049F0 / fn_80304B00). The record
is one persistent buffer per player there (lbl_80506DE8), so words a kind does not write
keep their old values; Gc.rec models that. Files are read from the game's own archives at
run time (rarc.py; the disc path: $FSA_DISC or a harness-disc/A/files/GC4Sword_usa found
above the worktree) and are never written anywhere.
"""
import os, struct, sys

HERE = os.path.dirname(os.path.abspath(__file__))
NWORDS = [26, 24, 16, 12]          # 0x0202F3F0 / lbl_80541618: words per record by link count

def header(kind, sel=0, b0=0, b1=0, b2=0):
    """word 0 of a record: byte 3 = kind << 4 | sel (word count select: 26/24/16/12 words)"""
    return b0 | b1 << 8 | b2 << 16 | (kind << 28) | (sel << 24)

# ---------------------------------------------------------------------------------------
# the disc

def disc_root():
    p = os.environ.get("FSA_DISC")
    if p: return p
    d = HERE
    while d != "/":
        c = os.path.join(d, "harness-disc/A/files/GC4Sword_usa")
        if os.path.isdir(c): return c
        d = os.path.dirname(d)
    raise SystemExit("no disc: set FSA_DISC to the extracted files/GC4Sword_usa directory")

_arcs = {}
def disc_file(arc, name):
    sys.path.insert(0, HERE)
    import rarc
    if arc not in _arcs: _arcs[arc] = rarc.Rarc(os.path.join(disc_root(), arc))
    return _arcs[arc].get(name)

# fn_80303CE4: the files of the GBA program, queued when a GBA connects (name, GBA address,
# compressed flag field_0x11a: 1 = Yaz0, the client inflates it). English font (fn_801365A8 0/1).
BOOT_FILES = [
    ("end_code_scl.bin", 0xAAAAAAAA, 0), ("sound_data.szs", 0x02033000, 1),
    ("gb_ch_obj_base_sch.szs", 0x06010000, 1), ("gb_cl_obj_base_scl.szs", 0x05000201, 1),
    ("player_sch.szs", 0x02034000, 1), ("bg_a_spl.szs", 0x0203C000, 1),
    ("player_sob.szs", 0x02010000, 1), ("enemy_both_sob.szs", 0x02021000, 1),
    ("enemy_both2_sob.szs", 0x02018E00, 1), ("moji_english_sch.szs", 0x02038000, 1),
    ("end_code_scl.bin", 0xFFFFFFFF, 0),
]
# fn_80303870 (a stage starts: getStageBgName_802D9C4C "a", fn_802D9C1C "0") and the room's two
# view grids (fn_803049F0 then fn_80304B00, stage 011 = 1-2, screen 00, layer 8 -> _1).
def stage_files(bg="a", tr="0", stage="011", screen="00", layer=8):
    return [
        ("data.arc", f"bg_{bg}_sch.szs", 0x06000000, 1),
        ("data.arc", f"bg_{bg}_gb_scl.szs", 0x05000001, 1),
        ("data.arc", f"gb_ch_obj_tr_sch{tr}.szs", 0x06017000, 1),
        (f"Boss/boss{stage}.arc", f"d_map{stage}_{screen}_mmm_2_{layer - 7}.szs", 0x0600C000, 1),
        (f"Boss/boss{stage}.arc", f"d_map{stage}_{screen}_mmm_1_{layer - 7}.szs", 0x0600E000, 1),
    ]

# ---------------------------------------------------------------------------------------
# the GameCube's record for one player

HIDDEN = (0x80, 0xE0, 1)           # x low, y, x bit 8: the hidden sprite / mark (x 0x180, y 0xE0)

class Hud:
    """What fillRecordHeader_803085A4 puts in word 1, by phase (lbl_80506D48)."""
    def __init__(self):
        self.peak = 0          # field_0x4_0 (5 bits, lbl_80506D38: the GBA keeps the maximum)
        self.life = 12         # phases 0/2 field_0x5_0 (7 bits, lbl_80529DEC.field_0xd8)
        self.maxlife = 12      # phases 0/2 field_0x4_5 = maxlife / 4 - 1 (field_0xc8)
        self.win = 1           # phases 0/2 field_0x6_0 (fn_8037EE8C, 2 bits)
        self.gems = 0          # phases 0/2 14-bit value + 5000 (field_0xe8: rupees / force gems)
        self.flag57 = 0        # phases 0/2 field_0x5_7
        self.mode1 = 0         # phase 1 field_0x4_5 (count | busy << 1 | timed, 2 bits)
        self.mode1b = 15       # phase 1 field_0x5_4 (15 unless set: field_0xf8)
        self.timer = 0         # phase 3 t (0-31: field_0x5_0 << 1 | field_0x4_7)
        self.offmode = 0       # phase 3 mOffsetMode (2 bits)
        self.p3_45 = 0         # phase 3 field_0x4_5 (2 bits)
        self.p3_56 = 0         # phase 3 field_0x5_6
        self.p3_57 = 0         # phase 3 field_0x5_7
        self.states = 0        # odd phases, fn_80306A94: field_0x6 (4 x 2 bits)
        self.f74 = 0           # odd phases: field_0x7_4 (4 x 1 bit)
        self.f70 = 0           # odd phases: field_0x7_0 (4 x 1 bit)
    def word1(self, phase, regular):
        b = bytearray(4)
        b[0] = self.peak & 0x1F
        if phase & 1 == 0:
            v = max(0, min(14999, self.gems + 5000))
            b[0] |= ((self.maxlife // 4 - 1) & 7) << 5
            b[1] = (self.life & 0x7F) | (self.flag57 & 1) << 7
            b[2] = (v & 0x3F) << 2 | (self.win & 3)
            b[3] = (v >> 6) & 0xFF
        elif phase == 1:
            b[0] |= (self.mode1 & 3) << 5
            b[1] = (self.mode1b & 0xF) << 4
        else:
            b[0] |= (self.timer & 1) << 7 | (self.p3_45 & 3) << 5
            b[1] = (self.timer >> 1 & 0xF) | (self.offmode & 3) << 4 | (self.p3_56 & 1) << 6 | (self.p3_57 & 1) << 7
        if phase & 1 and regular:
            b[2] = self.states & 0xFF
            b[3] = (self.f74 & 0xF) << 4 | (self.f70 & 0xF)
        return bytes(b)

class Gc:
    def __init__(self, sel=1, player=0):
        self.sel, self.player, self.phase = sel, player, 0
        self.n = NWORDS[sel]
        self.rec = bytearray(0x68)
        self.hud = Hud()
        self.valid = 0         # mValid: layer - 7 in a sub-area (layer >= 8), else 0
        self.f25 = 1           # field_0x2_5
        self.f32 = 0           # field_0x3_2
        self.links = 0         # field_0x1_0: lbl_8053ACF8 bits
    def head(self, kind, mask=0, regular=False):
        r = self.rec
        r[1] = (mask & 0xF) << 4 | (self.links & 0xF)
        r[2] = self.phase << 6 | (self.f25 & 1) << 5 | (self.valid & 7) << 2 | self.player
        r[3] = kind << 4 | (self.f32 & 3) << 2 | self.sel
        r[4:8] = self.hud.word1(self.phase, regular)
    def finish(self, corrupt=False):
        r = self.rec
        r[0] = (sum(r[8:self.n * 4]) + (1 if corrupt else 0)) & 0xFF
        self.phase = (self.phase + 1) & 3
        return list(struct.unpack_from(f"<{self.n}I", r))
    def put(self, i, w): struct.pack_into("<I", self.rec, i * 4, w & 0xFFFFFFFF)
    @staticmethod
    def mark(x, y, id_=0, scroll=0, sbit=0):
        """a player mark / sprite entry: bytes id low, y, x low, then the byte-3 bits"""
        return (id_ & 0xFF) | (y & 0xFF) << 8 | (x & 0xFF) << 16 | ((x >> 8) & 1 | (id_ >> 8 & 3) << 1 | (sbit & 1) << 3 | (scroll & 0xF) << 4) << 24
    @staticmethod
    def sprite(x, y, id_, kind=0, f34=0, f33=0):
        return (id_ & 0xFF) | (y & 0xFF) << 8 | (x & 0xFF) << 16 | ((x >> 8) & 1 | (id_ >> 8 & 3) << 1 | (f33 & 1) << 3 | (f34 & 1) << 4 | (kind & 7) << 5) << 24

    def idle(self, kind=9, msgflag=0, overlay=0):
        """fn_8030801C: kind 9 (menus) or 13; marks and sprite words hidden, scroll 0"""
        self.head(kind)
        for i in range(4):
            sbit = msgflag if i == 1 else overlay if i == 3 else 0
            self.put(2 + i, self.mark(0x180, 0xE0, 0, 0, sbit))
        for i in range(self.n - 7):
            self.put(6 + i, self.sprite(0x180, 0xE0, 0))
        return self.finish()

    def view(self, marks, scroll, sprites, mask, kind=5, msgflag=0, overlay=0, corrupt=False):
        """fn_80306A94: four marks (x, y, id or None = hidden), the 9-bit scroll, the sprite
        words (x, y, id, kind, f34, f33), the layer mask word (lbl_80506D48 even: low half)"""
        m = 0
        for i, mk in enumerate(marks):
            if mk is not None and mk[3:4] == (1,): m |= 1 << i
        self.head(kind, m, regular=True)
        sx, sy = scroll
        sc = [(sx >> 5) & 0xF, sy >> 5 & 0xF]
        for i in range(4):
            mk = marks[i] if i < len(marks) else None
            x, y, id_ = (0x180, 0xE0, 0) if mk is None else mk[:3]
            if i == 0: scr, sb = (sx >> 5) & 0xF, (sx >> 4) & 1
            elif i == 1: scr, sb = sx & 0xF, msgflag
            elif i == 2: scr, sb = (sy >> 5) & 0xF, (sy >> 4) & 1
            else: scr, sb = sy & 0xF, overlay
            self.put(2 + i, self.mark(x, y, id_, scr, sb))
        for i in range(self.n - 7):
            s = sprites[i] if i < len(sprites) else (0x180, 0xE0, 0)
            self.put(6 + i, self.sprite(*s))
        self.put(self.n - 1, mask)
        return self.finish(corrupt)

    def file_header(self, flag, addr):
        self.head(6)
        self.put(2, flag)          # swapBytes(field_0x11a): the GBA reads byte 8
        self.put(3, addr)          # swapBytes(mAddress): the GBA reads the word as is
        return self.finish()
    def file_chunk(self, words, pos):
        """kinds 7 / 8: up to n - 2 data words in file byte order; the last one is kind 8 and
        leaves the rest of the record as it was"""
        self.head(7)
        k = 7
        for i in range(self.n - 2):
            self.put(2 + i, words[pos]); pos += 1
            if pos >= len(words):
                k = 8; break
        self.rec[3] = (self.rec[3] & 0x0F) | k << 4
        return self.finish(), pos, k == 8
    def message(self, kind, codes):
        """kinds 10-12: n - 2 words of two 16-bit codes (swapBytes: the GBA reads halfwords)"""
        self.head(kind)
        codes = list(codes) + [0] * (2 * (self.n - 2) - len(codes))
        for i in range(self.n - 2):
            self.put(2 + i, codes[2 * i] | codes[2 * i + 1] << 16)
        return self.finish()

def ack(key): return None if key is None else key & 0xFF     # the GameCube's mKeys >> 24

# ---------------------------------------------------------------------------------------
# the GameCube's file queue (fn_80304FB0) and message sender, as generators: each `yield`
# is one frame's (record words, GBA keys); it receives the key word that frame returned

def send_file(gc, data, addr, flag, keys=lambda: 0, filler=9):
    words = list(struct.unpack(f">{(len(data) + 3) // 4}I", data.ljust((len(data) + 3) & ~3, b"\0")))
    # GameCube words are the file's bytes big-endian; on the wire the GBA sees file byte order
    words = [struct.unpack("<I", struct.pack(">I", w))[0] for w in words]
    tries = 0
    while True:
        tries += 1
        key = yield gc.file_header(flag, addr), keys()
        pos, last = 0, False
        while not last:
            rec, pos, last = gc.file_chunk(words, pos)
            key = yield rec, keys()
        wait = 60                  # field_0x10c: frames to wait for ack 2, then resend
        while True:
            done = ack(key) == 2
            key = yield gc.idle(filler), keys()
            if done: return tries
            wait -= 1
            if wait == 0: break

def send_message(gc, codes, keys=lambda: 0, filler=None, lose_end=False):
    """fn_80307B58 + the resend branch of fn_80304FB0: kind 10 first, 11 in between, 12 last;
    then up to 40 frames waiting for ack 3, after which the whole message goes again"""
    per = 2 * (gc.n - 2)
    while True:
        pos, kind = 0, 10
        while True:
            part = codes[pos:pos + per]; pos += per
            k = 12 if pos >= len(codes) else kind
            rec = gc.message(k, part)
            if k == 12 and lose_end:           # link noise: the GBA drops the end, so no ack 3
                rec[0] ^= 0x5A; lose_end = False
            key = yield rec, keys()
            kind = 11
            if k == 12: break
        wait = 0
        while True:
            if ack(key) == 3: return
            wait += 1
            if wait > 40: break
            key = yield (filler() if filler else gc.idle(9, msgflag=1)), keys()

# GBA keys as KEYINPUT bits (pressed = 1 here; the shim takes pressed keys)
A, B, SELECT, START, RIGHT, LEFT, UP, DOWN, R, L = (1 << i for i in range(10))

def scripted(genfn):
    def f(frame, st, key):
        if "g" not in st:
            st["g"] = genfn(st)
            return next(st["g"])
        try: return st["g"].send(key)
        except StopIteration:
            st.setdefault("done", frame)
            st.setdefault("gc", Gc()); return st["gc"].idle(9), 0
    f.__doc__ = genfn.__doc__
    return f

# ---------------------------------------------------------------------------------------
# scenarios

def idle(f, st, keys):
    """kind 9 records (nothing to show: menus, loading) every frame"""
    return [header(9)] + [0] * (NWORDS[0] - 1), 0

def boot_set(gc, keys=lambda: 0):
    for _ in range(5):                         # lbl_80506D58 = 5 filler records after linking
        yield gc.idle(9), keys()
    for name, addr, flag in BOOT_FILES:
        yield from send_file(gc, disc_file("data.arc", name), addr, flag, keys)

def stage_set(gc, keys=lambda: 0, **kw):
    for arc, name, addr, flag in stage_files(**kw):
        yield from send_file(gc, disc_file(arc, name), addr, flag, keys)

@scripted
def boot(st):
    """the boot file set (fn_80303CE4, 11 files, Yaz0, ack 2), 2 GBAs (24-word records)"""
    gc = Gc(sel=1)
    yield from boot_set(gc)

@scripted
def boot_resend(st):
    """a file the GBA does not acknowledge in time is resent (60 frames, then header again)"""
    gc = Gc(sel=1)
    for _ in range(3): yield gc.idle(9), 0
    data = disc_file("data.arc", "gb_cl_obj_base_scl.szs")
    # the first copy goes out with a broken checksum in its last chunk, so no ack 2 comes
    words = list(struct.unpack(f"<{(len(data) + 3) // 4}I", data.ljust((len(data) + 3) & ~3, b"\0")))
    yield gc.file_header(1, 0x05000201), 0
    pos, last = 0, False
    while not last:
        rec, pos, last = gc.file_chunk(words, pos)
        if last: rec[0] ^= 0x55
        yield rec, 0
    for _ in range(60): yield gc.idle(9), 0
    yield from send_file(gc, data, 0x05000201, 1)

def views(gc, frames, keys=lambda f: 0, kind=5):
    """regular view records: marks walk, the scroll pans, sprites of every kind move"""
    h = gc.hud
    for f in range(frames):
        h.life = 12 - (f // 20) % 13; h.maxlife = 4 * (1 + (f // 50) % 5)
        h.gems = (f * 37) % 9000 - 2000; h.peak = (f // 7) % 32; h.win = f % 4
        h.timer = (f // 15) % 32; h.offmode = (f // 40) % 4; h.p3_45 = (f // 30) % 4
        h.p3_56 = (f // 25) & 1; h.p3_57 = (f // 60) & 1; h.flag57 = (f // 45) & 1
        h.mode1 = (f // 35) % 4; h.mode1b = 15 if f < 60 else (f // 10) % 16
        h.states = (f * 0x1B) & 0xFF; h.f74 = (f // 9) % 16; h.f70 = (f // 11) % 16
        gc.valid = 1 if (f // 80) % 2 else 0
        gc.f32 = [1, 0, 2, 0, 3, 0][(f // 40) % 6]   # each screen effect, then off (so the next can start)
        gc.f25 = 0 if f % 90 < 70 else 1
        gc.links = (f // 13) % 16
        marks = []
        for i in range(4):
            if (f // 30 + i) % 5 == 4: marks.append(None); continue
            x = (40 + 30 * i + f * (i + 1)) % 0x200
            y = (60 + 20 * i + f // 2) % 0xA0
            marks.append((x, y, 0x10 + i * 0x40 + (f // 8) % 4, 1 if gc.valid == 0 else 0))
        scroll = ((f * 3) % 0x200, (f * 2 + 16) % 0x200)
        sprites = []
        for i in range(gc.n - 7 - (f // 20) % 5):
            sprites.append(((16 * i + f) % 0x200, (8 * i + 3 * f) % 0xA0 + 8, (0x37 * i + f // 4) % 0x400,
                            (7 - i * 8 // (gc.n - 7)) & 7, (i + f // 16) & 1, (i // 3 + f // 32) & 1))
        mask = (0x0F0F0F0F << (f % 4)) & 0xFFFFFFFF if f % 2 == 0 else 0x00FF00FF ^ f
        overlay = 1 if (f // 64) % 2 else 0
        msgflag = 1 if (f // 100) % 3 == 2 else 0
        yield gc.view(marks, scroll, sprites, mask, kind, msgflag, overlay, corrupt=(f == 77)), keys(f)

@scripted
def stage(st):
    """boot set, a stage's BG tiles + palette + boss OBJ tiles, a room's two view grids, then views"""
    gc = Gc(sel=1)
    yield from boot_set(gc)
    yield from stage_set(gc)
    yield from views(gc, 200)

@scripted
def view(st):
    """boot set + stage, then 600 frames of kind 5 views (every word-1 phase, overlay, sub-areas),
    kind 14 views, a room change (new view grids), keys held and tapped"""
    gc = Gc(sel=1)
    yield from boot_set(gc)
    yield from stage_set(gc)
    def keys(f): return [0, A, B, A | B, RIGHT, LEFT | UP, DOWN, START, SELECT, R, L, R | L][(f // 12) % 12]
    yield from views(gc, 300, keys)
    yield from views(gc, 60, keys, kind=14)
    yield from stage_set(gc, screen="01")
    yield from views(gc, 240, keys)

@scripted
def msg(st):
    """boot set, then kinds 9 / 13, messages (10-12, ack 3) short and long, one unacknowledged
    and resent, records of 16 and 12 words"""
    gc = Gc(sel=1)
    yield from boot_set(gc)
    for _ in range(30): yield gc.idle(9), 0
    for _ in range(30): yield gc.idle(13), 0
    # FIXME: the codes' meaning is not known yet (fn_8037F0CC); 0xFFFF starts a buffer
    text = [0xFFFF] + [0x20 + (i * 7) % 0x5F for i in range(60)]
    yield from send_message(gc, text)
    for _ in range(20): yield gc.idle(9), 0
    long = [0xFFFF] + [0x41 + i % 26 for i in range(300)]
    yield from send_message(gc, long)
    yield from views(gc, 60)
    yield from send_message(gc, [0xFFFF, 0x48, 0x49], lose_end=True)
    for sel in (2, 3):
        g2 = Gc(sel=sel); g2.phase = gc.phase
        for _ in range(10): yield g2.idle(9), 0
        yield from send_message(g2, [0xFFFF] + list(range(0x30, 0x60)))
        yield from views(g2, 40)
        gc.phase = g2.phase

@scripted
def keys(st):
    """kind 9 records with every key pattern (the key word, its CRC and ack byte)"""
    gc = Gc(sel=0)
    for f in range(400):
        k = (f * 0x9E37) >> 6 & 0x3FF if f >= 100 else (1 << (f // 10) % 10)
        yield gc.idle(9), k

@scripted
def sound(st):
    """boot set, then word 1's sound request (field_0x4_0, -> 0x03001529) walking 0x11,
    1..0x10, 0x12, 0x11, each held 6 records with 6 quiet ones between"""
    gc = Gc(sel=1)
    yield from boot_set(gc)
    for v in [0x11] + list(range(1, 0x11)) + [0x12, 0x11]:
        for k in range(12):
            gc.hud.peak = v if k < 6 else 0
            yield gc.idle(9), 0

SCENARIOS = {"idle": idle, "boot": boot, "boot_resend": boot_resend, "stage": stage,
             "view": view, "msg": msg, "keys": keys, "sound": sound}
# frames each scenario needs (harness.py's default when --frames is not given)
FRAMES = {"idle": 120, "boot": 1000, "boot_resend": 100, "stage": 1420, "view": 2060,
          "msg": 1300, "keys": 407, "sound": 1250}

def get(name): return SCENARIOS[name]

if __name__ == "__main__":
    for k, v in SCENARIOS.items(): print(f"{k:12s} {FRAMES[k]:5d}  {v.__doc__.strip().splitlines()[0]}")
