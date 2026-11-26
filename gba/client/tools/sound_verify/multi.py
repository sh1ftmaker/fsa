import sys, os, subprocess
sys.path.insert(0, ".")
import pokerun, harness
only = open("only.txt").read().strip()
n = int(sys.argv[1]); seeds = [int(x) for x in sys.argv[2].split(",")]
subprocess.run([sys.executable, "gba/client/tools/build.py", "--only", only], check=True, stdout=subprocess.DEVNULL)
syms = {}
for line in open("gba/client/symbols.txt"):
    p = line.split()
    if len(p) >= 4 and not line.startswith("#"): syms[p[3]] = (int(p[0], 16), int(p[1], 16))
union = None
tot_masked = 0
for sd in seeds:
    a, ca = pokerun.run("orig", n, sd, cov=True)
    b, _ = pokerun.run("c", n, sd)
    if union is None: union = bytearray(len(ca))
    for i, v in enumerate(ca):
        if v: union[i] = 1
    bad = masked = 0
    def norm(x):
        iw = bytearray(x[0])
        for c in range(4):
            o = 0xA84 + c * 0x78
            if iw[o + 1] == 0: iw[o + 0x14:o + 0x18] = bytes(4)
        return (bytes(iw), x[1], x[2])
    for f, (x, y) in enumerate(zip(a, b)):
        if x != y:
            if norm(x) == norm(y): masked += 1
            else:
                d = [hex(0x03000000 + i) for i in range(0x1204) if x[0][i] != y[0][i]]
                e = [hex(0x04000060 + i) for i in range(0x30) if x[1][i] != y[1][i]]
                print("seed", sd, "frame", f, d[:10], len(d), e[:6], "req", x[2].hex(), y[2].hex()); bad += 1
                if bad > 2: break
    print("seed", sd, "DIFF" if bad else "identical", "masked", masked, flush=True)
base = 0x02025800
unc = {}
for nme, (a0, sz) in syms.items():
    if not (0x0202CE04 <= a0 <= 0x0202ED7C): continue
    un = [a0 + 2 * i for i in range(sz // 2) if not union[(a0 - base) // 2 + i]]
    rng = []
    for v in un:
        if rng and v == rng[-1][1] + 2: rng[-1][1] = v
        else: rng.append([v, v])
    pct = 100 - 100 * len(un) // (sz // 2)
    print(nme, f"{pct}%", " ".join(f"{x:07X}-{y:07X}" for x, y in rng) if len(un) and pct > 0 else "")
