"""Drive sound requests by poking the request byte (0x03001529) at line 16 of chosen frames,
identically in both builds, so record-arrival timing cannot differ."""
import sys, os, subprocess, random
sys.path.insert(0, "gba/client/tools")
os.environ.setdefault("GBA_C_OUT", os.path.join(os.getcwd(), "build/gba/c-poke"))
import harness, scenarios
SD = open("sd.bin", "rb").read()

def schedule(n, seed):
    rnd = random.Random(seed)
    s = {}
    s[20] = 0x11
    for f in range(30, n):
        if f % int(os.environ.get("EVERY", "4")) == 0 and rnd.random() < 0.8:
            s[f] = rnd.choice(list(range(1, 0x11)) * 3 + [0x11, 0x12])
    return s

NOP_FN = 0x02027DDD     # fn_02027DDC: bx lr (a harmless Thumb function for hooks / queue calls)

def cmd_schedule(n, seed):
    rnd = random.Random(seed + 1000)
    s = {}
    for f in range(40, n, int(os.environ.get("CEVERY", "23"))):
        if rnd.random() < 0.75:
            k = rnd.choice(["pause", "tempo", "vol41", "hookflag", "mute", "pan", "expr", "bend", "fade", "pausemask",
                            "call", "sethook", "setnote", "nop300", "nop304", "tempo", "pan", "expr"])
            pl = rnd.choice([0, 1, 2, 3, 4, 4, 4, 5, 19])
            mask = rnd.choice([0x3FF, 1, 2, 3, 0x155, 0x8, 0x10, 0x2AA, 0x7FFFF, 0xFFFFE, 0x10, 0x5])
            if k == "pause": c = (3, pl, rnd.choice([0, 1]))
            elif k == "tempo": c = (4, pl, rnd.choice([0, 30, 70, (-25) & 0xFFFFFFFF, (-60) & 0xFFFFFFFF]))
            elif k == "vol41": c = (5, pl, rnd.choice([0x80, 0x40, 0xC0, 0x20]))
            elif k == "hookflag": c = (6, pl, rnd.choice([0, 1]))
            elif k == "mute": c = (0x100, pl << 16 | rnd.choice([0, 0, 1]), mask)
            elif k == "pan": c = (0x101, pl << 16 | rnd.choice([0x00, 0x20, 0x40, 0x60, 0x7F]), mask)
            elif k == "expr": c = (0x102, pl << 16 | rnd.choice([0x80, 0x40, 0x10, 0xFF]), mask)
            elif k == "bend": c = (0x103, pl << 16 | rnd.choice([2, 4, 12]) << 8 | rnd.choice([0, 5, 0x20, 0xF0, 0x7F]), mask)
            elif k == "fade": c = (0x200, rnd.choice([1, 20, 60]), mask)
            elif k == "pausemask": c = (0x201, rnd.choice([0, 1]), mask)
            elif k == "call": c = (0x301, NOP_FN, 0)
            elif k == "sethook": c = (0x302, rnd.choice([0, NOP_FN]), 0)
            elif k == "setnote": c = (0x303, rnd.choice([0, NOP_FN]), 0)
            elif k == "nop300": c = (0x300, 1, 0)
            else: c = (0x304, 1, 0)
            s[f] = c
    return s

def enqueue(g, cmd, a, b):
    import struct
    w = struct.unpack("<I", bytes(g.read(0x03000288, 4)))[0]
    g.write(w, struct.pack("<HHII", cmd, 0, a, b))
    end = struct.unpack("<I", bytes(g.read(0x03000290, 4)))[0]
    w += 12
    if w == end: w = 0x03000050
    g.write(0x03000288, struct.pack("<I", w))

def run(build, n, seed, cov=False):
    g = harness.start(build)
    if cov: g.cover = bytearray((harness.MAIN_END - harness.MAIN_BASE) // 2)
    log = []
    gc = harness.GameCube(g, log)
    g.run(harness.FRAME - g.cycles() % harness.FRAME)
    sch = schedule(n, seed)
    csch = cmd_schedule(n, seed) if os.environ.get('CMDS') else {}
    gcs = scenarios.Gc(sel=1)
    snaps = []
    for f in range(n):
        t0 = g.cycles()
        g.run(16 * 1232)
        iw = g.read(0x03000000, 0x1204); io = g.io()
        snaps.append((bytes(iw), bytes(io[0x60:0x90]), bytes(g.read(0x03001529, 1))))
        if f == 1:
            r = harness.handshake(gc, 0); assert r is None, r
        elif f >= 2:
            if f == 5:
                g.write(0x02033000, SD)
                if os.environ.get('SYNTH'):
                    import synth
                    for a, d in synth.make_patches(int(os.environ['SYNTH'])): g.write(a, d)
            # the main loop is idle here (line 16): poke before the record arrives, so the
            # frame's work (which includes the sound update) sees it in both builds alike
            if f in sch: g.write(0x03001529, bytes([sch[f]]))
            if f in csch: enqueue(g, *csch[f])
            harness.frame_exchange(gc, gcs.idle(9))
        g.run(t0 + harness.FRAME - g.cycles())
    cover = g.cover
    g.close()
    return snaps, cover

if __name__ == "__main__":
    n, seed, only = int(sys.argv[1]), int(sys.argv[2]), sys.argv[3]
    subprocess.run([sys.executable, "gba/client/tools/build.py", "--only", only], check=True, stdout=subprocess.DEVNULL)
    a, ca = run("orig", n, seed, cov=True)
    b, _ = run("c", n, seed)
    bad = 0
    masked = 0
    def norm(x):
        iw = bytearray(x[0])
        for c in range(4):                    # level of an idle chan: garbage (see report)
            o = 0xA84 + c * 0x78
            if iw[o + 1] == 0: iw[o + 0x14:o + 0x18] = bytes(4)
        return (bytes(iw), x[1], x[2])
    for f, (x, y) in enumerate(zip(a, b)):
        if x != y and norm(x) == norm(y): masked += 1
        elif x != y:
            d = [hex(0x03000000 + i) for i in range(0x1204) if x[0][i] != y[0][i]]
            e = [hex(0x04000060 + i) for i in range(0x30) if x[1][i] != y[1][i]]
            print("frame", f, "IWRAM", d[:12], len(d), "IO", e[:8]); bad += 1
            if bad > 3: break
    act = sum(1 for x in a if any(x[1][:0x10]))
    print(f"masked idle-channel level diffs in {masked} frames")
    print(f"{'DIFF' if bad else 'identical'} over {n} frames; frames with PSG regs active: {act}")
    if len(sys.argv) > 4:
        base = 0x02025800
        import struct
        syms = {}
        for line in open("gba/client/symbols.txt"):
            p = line.split()
            if len(p) >= 4 and not line.startswith("#"): syms[p[3]] = (int(p[0],16), int(p[1],16))
        names = only.split(",")
        for nme in names:
            a0, sz = syms[nme]
            hw = sz // 2
            ex = sum(1 for i in range(hw) if ca[(a0 - base)//2 + i])
            print(f"{nme} {100*ex//max(hw,1)}%", end="; ")
        print()
        for nme in os.environ.get("UNC", "").split(","):
            if not nme: continue
            a0, sz = syms[nme]
            un = [a0 + 2 * i for i in range(sz // 2) if not ca[(a0 - base) // 2 + i]]
            rng = []
            for v in un:
                if rng and v == rng[-1][1] + 2: rng[-1][1] = v
                else: rng.append([v, v])
            print("UNC", nme, " ".join(f"{x:07X}-{y:07X}" for x, y in rng))
