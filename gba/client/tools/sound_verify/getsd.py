import sys, os
sys.path.insert(0, "gba/client/tools")
import harness
r = harness.run("orig", "boot", 1000)
ew = r["frames"][-1]["EWRAM"]
sd = bytes(ew[0x33000:0x33800])
open("sd.bin","wb").write(sd)
print(len(sd), sd[:64].hex())
nz = max(i for i,b in enumerate(sd) if b)
print("last nonzero", hex(nz))
