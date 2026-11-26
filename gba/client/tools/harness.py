#!/usr/bin/env python3
"""Run the GBA client in headless mGBA against a scripted GameCube, frame by frame, and
compare two builds (the original against the C decomp) on the same input stream.

The GameCube side follows the game's client thread (fn_80300E1C, tu_803006E8.cpp): the
boot handshake (GBAReset, game code, disc id, the 32-byte session packet, the tick echo),
then once a frame the record words and the key-word read (message 10). Each JOY command
is sent the way Dolphin's integrated mGBA does it (GBASIOJOYSendCommand), then the GBA
runs until its serial handler has acknowledged the command (JOYCNT cleared) or a limit
passes, so the exchange follows the program instead of fixed timings.

Words here are GBA-side values (what the program reads from JOY_RECV): the GameCube's
bytes b0..b3 of each 4-byte transfer, little-endian (record bytes in memory order).

usage:
  harness.py run SCENARIO [--build orig|c] [--frames N] [--out DIR]
  harness.py compare SCENARIO [--frames N] [--only NAMES]   (builds tools/build.py first)
  harness.py cover SCENARIO [--frames N] [--only NAMES]     which original code the scenario runs
     (halfwords, so pools count as not executed: 60-90 % is a fully covered function)
  harness.py shot SCENARIO FRAME[,FRAME...] OUTDIR [--build orig|c] [--only NAMES]
     PNGs of the screen at those frames (the frame numbers compare prints), OUTDIR/SCENARIO_BUILD_FRAME.png
  scenarios: see scenarios.py (python3 scenarios.py --list)
"""
import argparse, ctypes, hashlib, os, struct, subprocess, sys, zlib

HERE = os.path.dirname(os.path.abspath(__file__))
WT = os.path.dirname(os.path.dirname(os.path.dirname(HERE)))
GB = os.path.join(WT, "build/gba")
FRAME = 280896                 # GBA cycles per video frame
CMD_CYCLES = 1200              # one JOY command on the wire (~70 us)
ACK_LIMIT = 40000              # give the serial handler at most this long to acknowledge
MAIN_BASE, MAIN_END = 0x02025800, 0x02030598
# the GameCube's GBAReset comes at this frame: init (~0.5 M cycles, ending near the first
# frame boundary) is over by then in both builds, whatever their speed
HS_FRAME = 3
CODE_BASE, ROM_SIZE = 0x08010000, 0x80000   # tools/build.py CODE_BASE / CODE_END
REGIONS = {  # compared; excluded parts below
    "EWRAM": (0x02000000, 0x40000), "IWRAM": (0x03000000, 0x8000), "PAL": (0x05000000, 0x400),
    "VRAM": (0x06000000, 0x18000), "OAM": (0x07000000, 0x400),
}
EXCLUDE = [  # (start, end, why)
    (0x020258C0, 0x0202F3EE, "the original code (patched call sites, traps)"),
    (0x03003040, 0x03003070, "init copies 0x140 B from intr_main (0x020258FC): the tail is Thumb code"),
    (0x03007C00, 0x03008000, "stacks (frames of different code differ below sp)"),
]

class Gba:
    def __init__(self, path):
        self.L = ctypes.CDLL(os.path.join(GB, "libmgbashim.so"))
        self.L.shim_reg.restype = ctypes.c_uint32
        self.L.shim_cycles.restype = ctypes.c_uint64
        self.L.shim_video.restype = ctypes.POINTER(ctypes.c_uint8)
        r = self.L.shim_init(path.encode())
        if r: raise SystemExit(f"shim_init {path}: {r}")
    def close(self): self.L.shim_deinit()
    cover = None                       # bytearray of executed halfwords of client_main
    def run(self, n):
        if n <= 0: return
        if self.cover is not None:
            m = (ctypes.c_uint8 * len(self.cover)).from_buffer(self.cover)
            self.L.shim_run_cover(int(n), MAIN_BASE, m, len(self.cover))
        else:
            self.L.shim_run(int(n))
    def cycles(self): return self.L.shim_cycles()
    def pc(self): return self.L.shim_reg(15)
    def read(self, a, n):
        b = (ctypes.c_uint8 * n)(); self.L.shim_read(a, b, n); return bytes(b)
    def write(self, a, data):
        b = (ctypes.c_uint8 * len(data)).from_buffer_copy(data); self.L.shim_write(a, b, len(data))
    def io(self):
        b = (ctypes.c_uint8 * 0x400)(); self.L.shim_io(b); return bytes(b)
    def vcount(self): return struct.unpack_from("<H", self.io(), 0x006)[0]
    def joycnt(self): return struct.unpack_from("<H", self.io(), 0x140)[0]
    def joy(self, cmd, data=b"\0\0\0\0\0"):
        d = (ctypes.c_uint8 * 5).from_buffer_copy(data.ljust(5, b"\0"))
        n = self.L.shim_joy(cmd, d)
        self.run(CMD_CYCLES)
        t = 0
        while self.joycnt() & 7 and t < ACK_LIMIT:
            self.run(256); t += 256
        return n, bytes(d)
    def keys(self, k): self.L.shim_keys(k)
    def screen(self):
        """the last frame mGBA drew: 240 x 160, 4 bytes a pixel (R, G, B, unused)"""
        return ctypes.string_at(self.L.shim_video(), 240 * 160 * 4)

def write_png(path, rgbx, w=240, h=160):
    """a plain 8-bit RGB PNG (no Pillow in build/venv)"""
    rows = b"".join(b"\0" + bytes(b for i in range(y * w, (y + 1) * w) for b in rgbx[4 * i:4 * i + 3])
                    for y in range(h))
    chunk = lambda t, d: struct.pack(">I", len(d)) + t + d + struct.pack(">I", zlib.crc32(t + d))
    open(path, "wb").write(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0))
                           + chunk(b"IDAT", zlib.compress(rows, 9)) + chunk(b"IEND", b""))

class GameCube:
    """The SDK's GBA calls as the client thread uses them."""
    def __init__(self, gba, log):
        self.g, self.log = gba, log
    def reset(self):
        n, d = self.g.joy(0xFF); return d[2] if n > 0 else None
    def status(self):
        n, d = self.g.joy(0x00); return d[2] if n > 0 else None
    def read(self):
        n, d = self.g.joy(0x14)
        if n <= 0: return None, None
        w = struct.unpack_from("<I", d)[0]; self.log.append(("read", w)); return w, d[4]
    def write(self, w):
        n, d = self.g.joy(0x15, struct.pack("<I", w)); self.log.append(("write", w))
        return d[0] if n > 0 else None

def boot_image(port=0, tick=0x12345678):
    """client_thread.bin as the game patches it before GBAJoyBoot, plus what the BIOS's JOY
    boot leaves in the header (0xC4 boot mode 1 = JOY bus, 0xC5 the port: FIXME, assumed
    from the packet the GameCube expects, {1, port, 0, 1, tick})."""
    img = bytearray(open(os.path.join(GB, "client_thread.bin"), "rb").read())
    img[0xAC:0xB0] = b"G4SE"
    img[0xC4] = 1; img[0xC5] = port
    struct.pack_into(">I", img, 0xC8, tick)   # the GameCube writes its OSTick big-endian
    img[0xBD] = (-(sum(img[0xA0:0xBD]) + 0x19)) & 0xFF
    p = os.path.join(GB, f"boot_p{port}_{os.getpid()}.bin"); open(p, "wb").write(img); return p

def start(build, port=0):
    bp = boot_image(port)
    g = Gba(bp)
    os.remove(bp)
    if build != "orig":
        out = os.environ.get("GBA_C_OUT") or os.path.join(GB, "c")
        main = open(os.path.join(out, "client_main_patched.bin"), "rb").read()
        code = open(os.path.join(out, "code.bin"), "rb").read()
    # run until the stub has unpacked client_main and jumped there
    t = 0
    while not (MAIN_BASE <= g.pc() < MAIN_END):
        g.run(64); t += 64
        if t > 2_000_000: raise SystemExit("stub never reached client_main")
    if build != "orig":
        g.write(MAIN_BASE, main)
        # the C code runs from a cartridge ROM (build.py CODE_BASE) that reads as open bus
        # everywhere else, so the program sees no cartridge either way
        buf = (ctypes.c_uint8 * len(code)).from_buffer_copy(code)
        r = g.L.shim_rom(buf, len(code), CODE_BASE - 0x08000000, ROM_SIZE)
        if r: raise SystemExit(f"shim_rom: {r}")
    return g

def handshake(gc, port=0):
    """messages 8 then the packet callback (fn_80300A8C) with an unchanged packet."""
    gc.reset()
    st = gc.status()
    if st != 0x28: return f"status {st} after reset"
    code, st = gc.read()
    if code != int.from_bytes(b"G4SE", "little"): return f"game code {code:#x}"
    if gc.status() != 0x20: return "no 0x20 after game code"
    gc.write(int.from_bytes(b"G4SE", "little"))
    if gc.status() != 0x30: return "no 0x30 after disc id"
    gc.write(4)
    pkt = b""
    for _ in range(8):
        if gc.status() != 0x38: return "packet word not ready"
        w, st = gc.read(); pkt += struct.pack("<I", w)
    if gc.status() != 0x30: return "no 0x30 before tick"
    gc.write(0x0BADF00D)
    if gc.status() != 0x38: return "tick not echoed"
    w, st = gc.read()
    if w != 0x0BADF00D: return f"tick echo {w:#x}"
    return None

def frame_exchange(gc, words):
    """message 10: the record's words, then the key word once RECV is clear."""
    sel = (words[0] >> 24) & 3
    for i, w in enumerate(words):
        # the first word waits for status 0x30; with 26-word records (sel 0) every word does,
        # otherwise the rest go out back to back
        if i == 0 or sel == 0:
            for _ in range(50):
                st = gc.status()
                if st is None: return None
                if st == 0x30: break
        gc.write(w)
    for _ in range(50):
        st = gc.status()
        if st is not None and st & 0x30 == 0x30 and not st & 2: break
    w, st = gc.read()
    return w

# what fn_020265A4 copies to IWRAM: the IRQ table, and intr_main with the literal pool after it
RAM_COPIES = [(0x0202FD00, 36, 0x030014C0), (0x020258FC, 0x140, 0x03002F30)]
_masked = {}

def masked_pointers():
    """the words build.py pointed at C functions, and their IWRAM copies: they hold C
    addresses in the C build, so neither build's are compared"""
    out = os.environ.get("GBA_C_OUT") or os.path.join(GB, "c")
    p = os.path.join(out, "ptrs.txt")
    if p not in _masked:
        ex = []
        for line in open(p) if os.path.exists(p) else ():
            a = int(line, 16); ex.append((a, a + 4, "patched pointer"))
            for src, n, dst in RAM_COPIES:
                if src <= a < src + n: ex.append((a - src + dst, a - src + dst + 4, "its IWRAM copy"))
        _masked[p] = ex
    return _masked[p]

def snapshot(g):
    s = {k: bytearray(g.read(a, n)) for k, (a, n) in REGIONS.items()}
    for a, e, _ in EXCLUDE + masked_pointers():
        for k, (b, n) in REGIONS.items():
            lo, hi = max(a, b), min(e, b + n)
            if lo < hi: s[k][lo - b:hi - b] = bytes(hi - lo)
    io = bytearray(g.io())
    for off in (0x006, 0x100, 0x104, 0x108, 0x10C, 0x150, 0x152, 0x154, 0x156, 0x158, 0x140, 0x202):
        io[off:off + 2] = b"\0\0"        # VCOUNT, timer counters, JOY regs, IF: live values
    io[0x004] &= ~7                      # DISPSTAT V-blank/H-blank/V-count flags
    if s["IWRAM"][0x14F0 + 0x46] & 0x80:   # State_030014F0.waveOn: H-blank DMA writes BG2/BG3
        for off in (0x018, 0x01C):       # HOFS every line, so their value at the snapshot is live
            io[off:off + 2] = b"\0\0"
    for off in (0x0B0, 0x0BC, 0x0C8, 0x0D4):  # an H-blank DMA's source moves every line, a
        cnt = struct.unpack_from("<H", io, off + 10)[0]   # stopped one's is stale
        if cnt & 0x3000 == 0x2000 or not cnt & 0x8000:
            io[off:off + 4] = b"\0\0\0\0"
    for off in (0x0B0, 0x0BC, 0x0C8, 0x0D4):  # a DMA fill's source on the stack: frames differ
        if 0x03007C00 <= struct.unpack_from("<I", io, off)[0] < 0x03008000:
            io[off:off + 4] = b"\0\0\0\0"
    s["IO"] = io
    return s

# The GameCube's exchange comes when the program waits for a record, after the V-blank
# handler: from line EXCHANGE_LINE on, the GBA runs until it is in its wait loop (by line
# WAIT_LIMIT). So no serial IRQ lands in the middle of other work (the V-blank handler's
# sound driver, say), where the build's speed would decide what it sees, and the work on a
# record has the most time before the next V-blank. The snapshot is taken there too.
EXCHANGE_LINE = 162
WAIT_LIMIT = 226
C_GRACE = 100
WAIT_LOOP = (0x02026D10, 0x02026D26)    # the original main loop waiting for a record

def wait_loop(build):
    if build == "orig": return WAIT_LOOP
    out = os.environ.get("GBA_C_OUT") or os.path.join(GB, "c")
    a, e = open(os.path.join(out, "wait.txt")).read().split()
    return int(a, 16), int(e, 16)

def run(build, scen, frames, port=0, cover=False, schedule=None, shots=()):
    """schedule: the frames the original was busy in (a run of the original returns it as
    res["busy"]); the C build gets its records at the same frames, and res["late"] lists
    the frames where it was not waiting when the original was (a real difference)"""
    import scenarios
    g = start(build, port)
    if cover: g.cover = bytearray((MAIN_END - MAIN_BASE) // 2)
    lo, hi = wait_loop(build)
    log = []
    gc = GameCube(g, log)
    # line up with a frame boundary of the GBA's own video timing
    # (VCOUNT 0: mGBA's frames do not start at multiples of FRAME cycles)
    while g.vcount() != 227: g.run(64)
    while g.vcount() != 0: g.run(8)
    res = {"frames": [], "keys": [], "log": log, "handshake": None, "busy": set(), "late": [], "straddle": set(), "idle_at": [],
           "shots": {}, "sent": {}}
    script = scenarios.get(scen)
    state = {}
    last_key = None
    base = g.cycles()
    for f in range(frames):
        t0 = base + f * FRAME                  # a fixed clock: run() overshoots a little
        # work that a V-blank interrupts reads V-blank counters (the spin angle, ...) at a
        # point that depends on the build's speed: note where the original's last record's
        # work is still going on just before this frame's V-blank (either build's: the two
        # snapshots after it are not compared)
        g.run(t0 + 159 * 1232 - g.cycles())
        if f - 1 > HS_FRAME and not lo <= g.pc() <= hi: res["straddle"].add(f - 1)
        g.run(t0 + EXCHANGE_LINE * 1232 - g.cycles())
        idle = False
        # the C build may take longer where the original waits in time: up to C_GRACE
        # lines into the next frame (still clear of its V-blank)
        limit = WAIT_LIMIT if schedule is None or f in schedule else 228 + C_GRACE
        while g.cycles() - t0 < limit * 1232:
            if lo <= g.pc() <= hi: idle = True; break
            g.run(32)
        res["idle_at"].append((g.cycles() - t0) // 1232)
        res["frames"].append(snapshot(g))
        if f in shots: res["shots"][f] = g.screen()   # past line 160: this frame is complete
        if f == HS_FRAME:
            res["handshake"] = handshake(gc, port)
        elif f > HS_FRAME and not res["handshake"]:
            # a record the program has no time for (it is still working on the last one: a
            # frame of heavy BG or sprite work) would be dropped, and where depends on the
            # build's speed: the GameCube waits a frame instead
            if schedule is not None:
                if f not in schedule and not idle: res["late"].append(f)
                idle = f not in schedule
            if not idle:
                res["busy"].add(f); res["keys"].append(None)
            else:
                words, keys = script(f - HS_FRAME - 1 - len(res["busy"]), state, last_key)
                # "poke" scenarios (gimmick, msgx, hud) also write RAM the GameCube cannot
                # reach, identically in both builds, to drive code no record stream does yet
                for a_, d_ in state.pop("poke", None) or []:
                    g.write(a_, bytes(d_))
                g.keys(keys)
                if words is not None:
                    res["sent"][f] = words[0] >> 28
                    res["keys"].append(frame_exchange(gc, words)); last_key = res["keys"][-1]
                else:
                    res["keys"].append(None)
        g.run(t0 + FRAME - g.cycles())
    res["cover"] = g.cover
    g.close()
    return res

def first_diff(a, b):
    for k in a:
        if a[k] != b[k]:
            i = next(i for i in range(len(a[k])) if a[k][i] != b[k][i])
            base = REGIONS[k][0] if k in REGIONS else 0x04000000
            return f"{k} @ 0x{base + i:08X}: {a[k][i]:02X} vs {b[k][i]:02X}"
    return None

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("mode", choices=["run", "compare", "cover", "shot"])
    ap.add_argument("scenario")
    ap.add_argument("shot_frames", nargs="?", help="shot: FRAME[,FRAME...]")
    ap.add_argument("outdir", nargs="?", help="shot: where the PNGs go")
    ap.add_argument("--frames", type=int, help="default: the scenario's FRAMES entry (scenarios.py)")
    ap.add_argument("--build", default="orig")
    ap.add_argument("--only")
    ap.add_argument("--all", action="store_true", help="list every differing frame (first byte of each)")
    # init's first pass over the empty record bakes in the V-blank count at its end, which
    # depends on init's speed (fn_020264C0's VRAM clear): frames 0-6 show it
    ap.add_argument("--from", dest="start", type=int, default=7,
                    help="compare from this frame on (default 7: past init's timing)")
    args = ap.parse_args()
    sys.path.insert(0, HERE)
    import scenarios
    if args.frames is None: args.frames = scenarios.FRAMES.get(args.scenario, 120)
    if args.mode == "cover":
        r = run("orig", args.scenario, args.frames, cover=True)
        cov = r["cover"]
        for line in open(os.path.join(os.path.dirname(HERE), "symbols.txt")):
            if line.startswith("#"): continue
            p = line.split(); a, n = int(p[0], 16), int(p[1], 16)
            hit = sum(cov[(a - MAIN_BASE) // 2 + k] for k in range(n // 2))
            if args.only is None or p[3] in args.only.split(","):
                print(f"{p[0]} {p[3]:24s} {hit * 200 // max(n, 2):3d} % of halfwords executed")
        return
    if args.mode == "run":
        r = run(args.build, args.scenario, args.frames)
        print("handshake:", r["handshake"] or "ok")
        # snapshot frame, the record kind sent after it, the key word it answered
        for i, k in enumerate(r["keys"]):
            f = i + HS_FRAME + 1
            print(f, r["sent"].get(f, "-"), None if k is None else f"{k:08X}")
        return
    def save(r):
        for f in want:
            p = os.path.join(args.outdir, f"{args.scenario}_{args.build}_{f}.png")
            write_png(p, r["shots"][f]); print(p)
    if args.mode == "shot":
        want = sorted(int(x) for x in args.shot_frames.split(","))
        args.frames = want[-1] + 1
        os.makedirs(args.outdir, exist_ok=True)
        if args.build == "orig":
            return save(run("orig", args.scenario, args.frames, shots=set(want)))
    own = "GBA_C_OUT" not in os.environ
    os.environ.setdefault("GBA_C_OUT", os.path.join(GB, f"c-{os.getpid()}"))
    if own:
        import atexit, shutil
        atexit.register(shutil.rmtree, os.environ["GBA_C_OUT"], True)
    cmd = [sys.executable, os.path.join(HERE, "build.py")] + (["--only", args.only] if args.only else [])
    subprocess.run(cmd, check=True)
    if args.mode == "shot":
        # the original's busy frames give the C build the same record schedule as in compare
        busy = run("orig", args.scenario, args.frames)["busy"]
        return save(run("c", args.scenario, args.frames, schedule=busy, shots=set(want)))
    a = run("orig", args.scenario, args.frames)
    b = run("c", args.scenario, args.frames, schedule=a["busy"])
    bad = False
    if b["late"]:
        print(f"{args.scenario}: the C build was still busy where the original waited for a record, "
              f"frames {b['late'][:10]}"); bad = True
        if not args.all: sys.exit(1)
    if a["handshake"] != b["handshake"]:
        print(f"{args.scenario}: handshake differs: {a['handshake']} vs {b['handshake']}"); sys.exit(1)
    cut, skip = a["straddle"] | b["straddle"], 0
    for f, (x, y) in enumerate(zip(a["frames"], b["frames"])):
        # a snapshot of the original mid-work (busy) catches either build half-way through
        # and the two snapshots (two OAM buffers) after a frame whose work a V-blank cut
        if f - 1 in cut: skip = 2               # the next two records' snapshots
        if f < args.start or f in a["busy"]: continue
        if skip: skip -= 1; continue
        d = first_diff(x, y)
        k0 = HS_FRAME + 1
        kx = a["keys"][f - k0] if k0 <= f < len(a["keys"]) + k0 else None
        ky = b["keys"][f - k0] if k0 <= f < len(b["keys"]) + k0 else None
        if d or kx != ky:
            print(f"{args.scenario}: {'difference' if args.all else 'first difference'} at frame {f}: {d or ''} keys {kx} vs {ky}")
            bad = True
            if not args.all: sys.exit(1)
    if args.all and bad: sys.exit(1)
    if a["log"] != b["log"]:
        i = next(i for i in range(min(len(a["log"]), len(b["log"]))) if a["log"][i] != b["log"][i])
        print(f"{args.scenario}: link words differ at #{i}: {a['log'][i]} vs {b['log'][i]}"); sys.exit(1)
    print(f"{args.scenario}: identical over {args.frames} frames "
          f"({len(a['log'])} link words, handshake {a['handshake'] or 'ok'}, "
          f"from frame {args.start}; not compared: {len(a['busy'])} busy frames, "
          f"{len(a['straddle'] | b['straddle'])} frames whose work a V-blank cut in either build)")

if __name__ == "__main__":
    main()
