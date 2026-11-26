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
1-3, overlay and sub-area flags, kind 14, a room change, keys) 130 / ~49 %. Per-function coverage over all
scenarios, poke ones included: README.md, "Per-function status".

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


# ---- poke scenarios (gfx2 agent): besides the records they write RAM in both builds, the
# 64 gimmick slots, the HUD numbers, the choice cursor, to reach code no record stream
# reaches yet (a room with gimmicks would). Weaker evidence than a pure record stream.
import random as _random
import struct
GIMMICK_KINDS = [0x01, 0x02, 0x10, 0x12, 0x14, 0x16, 0x17, 0x20, 0x26, 0x27, 0x30, 0x36, 0x37, 0x38,
    0x3A, 0x3F, 0x40, 0x41, 0x42, 0x43, 0x44, 0x45, 0x46, 0x47, 0x48, 0x49, 0x4E, 0x4F, 0x50, 0x52,
    0x5F, 0x68, 0x6A, 0x6B, 0x70, 0x71, 0x72, 0x74, 0x75, 0x76, 0x80, 0x81, 0x99, 0x9A, 0xAA, 0xAC,
    0xAE, 0xB8, 0xBF, 0xDC, 0xDD, 0xEA, 0xEB, 0xEC, 0xF9, 0xFA, 0x146, 0x19C, 0x19D, 0x2E0, 0x2E2,
    0x2E3, 0x2F0, 0x300, 0x302, 0x303, 0x304, 0x306, 0x307, 0x308, 0x309, 0x30A, 0x30C, 0x30D, 0x30E,
    0x30F, 0x310, 0x314, 0x318, 0x319, 0x31A, 0x31E, 0x31F, 0x322, 0x325, 0x326, 0x330, 0x348, 0x34A,
    0x34B, 0x358, 0x382, 0x385, 0x386, 0x390, 0x3A8, 0x3AA, 0x3AB, 0x3B8, 0x3EC, 0x05, 0x15, 0x77, 0x200]
def _gim_poke(rng):
    pos, kinds = [], []
    for i in range(64):
        if rng.random() < 0.1: pos.append(0xFFFF); kinds.append(rng.choice(GIMMICK_KINDS)); continue
        col, row = rng.randrange(3, 30) * 2, rng.randrange(3, 30) * 2
        blk = (col >= 32) | (row >= 32) << 1
        pos.append(blk * 0x400 + (row % 32) * 32 + col % 32)
        kinds.append(rng.choice(GIMMICK_KINDS))
    return [(0x03002EA0, struct.pack("<64H", *pos)), (0x03001430, struct.pack("<64H", *kinds)),
            (0x03003898, struct.pack("<I", rng.getrandbits(32))), (0x03001424, struct.pack("<I", rng.getrandbits(32)))]

@scripted
def gimmick(st):
    """stage, then views with the 64 gimmick slots and their flag words poked (random) every 10 frames"""
    gc = Gc(sel=1)
    yield from boot_set(gc)
    yield from stage_set(gc)
    rng = _random.Random(1234)
    for k in range(40):
        st["poke"] = _gim_poke(rng)
        yield from views(gc, 10)
SCENARIOS["gimmick"] = gimmick; FRAMES["gimmick"] = 1560

def _chars(rng, n, bad=0.05):
    return [rng.choice([0x3E00, 0x3FE0, 0x7FFF]) if rng.random() < bad else rng.randrange(0, 0x1F0) * 0x20 for _ in range(n)]

@scripted
def msgx(st):
    """boot set, then messages with control codes (newlines, colours, waits, sounds, choices,
    line counts), keys A now and then, the choice cursor (state +0x38) poked"""
    gc = Gc(sel=1)
    yield from boot_set(gc)
    rng = _random.Random(99)
    C = lambda n: _chars(rng, n)
    msgs = [
        [0xFFFF] + C(10) + [0xFFF0] + C(5) + [0xFFF0, 0xFFF0] + C(8) + [0xFFFE],
        [0xFFFF, 0xFFFC, 0xFFC2] + [0xFFF2] + C(2) + C(3) + [0xFB01] + C(4) + [0xFB00] + [0xFFF3] + C(2) +
            [0xFFF4] + C(2) + [0xFFF5] + C(2) + [0xFFF1] + C(2) + [0xFFD4] + C(3) + [0xFD00, 0xFD03, 0xFD0B, 0xFD07] +
            [0xFE03, 0xFE21, 0xFE45, 0xFE62, 0xFE8A, 0xFEA3, 0xFFB1] + C(20) + [0xFB02] + C(3) + [0xFB03] + C(3) + [0xFB04] + C(3),
        [0xFFFF, 0xFFC1] + C(12) + [0xFE01, 0xFE20, 0xFE41, 0xFE60, 0xFFB0, 0xFFD3] + C(30) + [0xFFF0] + C(4) + [0xFFFE],
        [0xFFFF] + [0xFFF6] + C(2) + [0xFFF7] + C(2) + [0xFFF8] + C(2) + [0xFFD6, 0xFFD1] + C(40) + [0xFFF0] + C(60),
        [0xFFFF, 0xFFC2, 0xFE02, 0xFE20, 0xFE40, 0xFE61, 0xFFB2] + C(16) + [0xFFC0] + C(5),
        [0xFFFF, 0xFFC3, 0xFE05, 0xFE21, 0xFE45, 0xFE62, 0xFE85, 0xFEA3, 0xFFB3] + C(50) + [0xFFFE],
        [0xFFFF] + C(126),
    ]
    f = [0]
    def keys():
        f[0] += 1
        st["poke"] = [(0x030014F0 + 0x38, bytes([(f[0] // 7) % 5]))]
        return A if (f[0] // 9) % 4 == 0 else 0
    for _ in range(10): yield gc.idle(9), 0
    for m in msgs:
        yield from send_message(gc, m, keys)
        for _ in range(25): yield gc.idle(9, msgflag=1), keys()
        for _ in range(10): yield gc.idle(9), keys()
SCENARIOS["msgx"] = msgx; FRAMES["msgx"] = 1700

@scripted
def hud(st):
    """stage, then views with the HUD / number fields of the state block poked every frame"""
    gc = Gc(sel=1)
    yield from boot_set(gc)
    yield from stage_set(gc)
    rng = _random.Random(7)
    vg = views(gc, 300)
    key = None
    for k in range(300):
        n = rng.choice([0, 0, 1, 5, 9, 10, 37, 99, rng.randrange(100)])
        cnt = rng.choice([-1, -5, -123, -9999, -12000, 0, 7, 42, 123, 4567, 9999, 10000, 32767, rng.randrange(-32768, 32767)])
        st["poke"] = [
            (0x030014F0 + 0x22, struct.pack("<hH", cnt, n)),
        ]
        if k % 20 == 0:
            st["poke"].append((0x030014F0 + 0x26, struct.pack("<H", 0x1E)))
        if (k // 25) % 2:
            st["poke"].append((0x030014F0 + 0x48, bytes([0x07])))
        rec = vg.send(key) if k else next(vg)
        key = yield rec
SCENARIOS["hud"] = hud; FRAMES["hud"] = 1470

@scripted
def overworld(st):
    """boot set + stage, then what the GameCube sends while the player is on the overworld
    (fn_80306A94 with player layer < 8): kind 5, valid 0, marks hidden, no sprite words, mark
    3's bit 0 (fn_8022F5B0: layer >= 8), the layer-8 mask (0 here), word 1 cycling its phases.
    Segments of 100 records: the HUD (phase 3 bit 15 = !fn_802DEBF8() && !fn_802DEBA0(), an
    item, 3 hearts, 123 rupees); no item (0xF); a countdown t = 25 (fn_8023BC38: > 20; the
    GameCube sends timers only at layer >= 8, so this one only shows BG1's right half); the
    header's field_0x2_5 (pause, a message); phase 0 bit 15 (fn_80379F84); phase 3 bit 15 off;
    then a message (an NPC on the overworld) with the HUD on"""
    gc = Gc(sel=1)
    yield from boot_set(gc)
    yield from stage_set(gc)
    h = gc.hud
    def base(**kw):
        h.life, h.maxlife, h.gems, h.mode1b, h.timer, h.p3_57, h.flag57 = 12, 12, 123, 3, 0, 1, 0
        gc.f25 = 0
        for k, v in kw.items():
            if k == "f25": gc.f25 = v
            else: setattr(h, k, v)
    def seg(n, **kw):
        base(**kw)
        for f in range(n):
            if h.timer > 20 and f % 60 == 59: h.timer -= 1      # the countdown, a second at a time
            yield gc.view([None] * 4, (0x40, 0x20), [], 0), 0
    yield from seg(100)
    yield from seg(100, mode1b=15)
    yield from seg(100, timer=25)
    yield from seg(100, f25=1)
    yield from seg(100, flag57=1)
    yield from seg(100, p3_57=0)
    base()
    # a message on the overworld (an NPC talks): records 10-12, then views with mark 1's bit
    # (message window state 1-5) until the GameCube closes it
    show = lambda: gc.view([None] * 4, (0x40, 0x20), [], 0, msgflag=1)
    yield from send_message(gc, [0xFFFF] + font_codes("Hello from the GBA") + [0xFFF0] + font_codes("A message window on")
                            + [0xFFF0] + font_codes("the overworld 0123456789") + [0xFFFE], filler=show)
    for _ in range(80): yield show(), 0
    yield from seg(40)
SCENARIOS["overworld"] = overworld; FRAMES["overworld"] = 1960

def font_codes(text):
    """message codes for text: a code is the byte offset of the glyph's top tile in
    moji_english_sch (16 glyphs of 8 x 16 a row, 0x400 bytes a row): '0' is row 11, 'G' row 12,
    'W' row 13, 'm' row 14; ' ' any code above 0x3DE0 (drawn blank). Other characters: blank."""
    rows = ["0123456789ABCDEF", "GHIJKLMNOPQRSTUV", "WXYZabcdefghijkl", "mnopqrstuvwxyz"]
    out = []
    for c in text:
        code = 0x3E00
        for r, chars in enumerate(rows):
            if c in chars: code = (11 + r) * 0x400 + chars.index(c) * 0x20
        out.append(code)
    return out

if __name__ == "__main__":
    for k, v in SCENARIOS.items(): print(f"{k:12s} {FRAMES[k]:5d}  {v.__doc__.strip().splitlines()[0]}")
