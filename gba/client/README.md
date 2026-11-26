# GBA client (client_thread.bin)

The program the GameCube game JoyBoots onto each linked GBA
(`startGbaClients_803007D0`, src/game/tu_803006E8.cpp). The goal is a functional C decomp:
first behaviour-equal C, verified in an emulator; byte matching later.

## Layout (from the binary; tools/extract.py)

- `client_thread.bin` (from `/GC4Sword_usa/Agb/client_thread.arc`, an uncompressed RARC):
  33,436 B multiboot image at 0x02000000, SHA-1 05025ac2. Its crt0 at 0x020000C0 jumps to
  0x02000144, which runs BIOS `LZ77UnCompWram` (SWI 0x11) on the 32,820 B at 0x02000268
  into 0x02025800 and jumps there. (The JOY-bus handshake at 0x020000E0 is skipped by the
  branch at 0x020000C0.)
- `client_main.bin`: the unpacked program, 44,440 B at 0x02025800-0x02030598, a second
  GBA header (game code g4se01) and the AGB SDK crt0 at 0x020258C0: IRQ/system stacks
  at 0x03007E00 / 0x03007FA0, IRQ vector (0x03007FFC) = the ARM dispatcher at 0x020258FC,
  then `bx` to the Thumb main loop. The dispatcher is the SDK's priority-ordered one
  (serial 0x80 first, then V-blank, V-count, H-blank, timers ...).

## Map (tools/trace.py -> tools/mksyms.py -> symbols.txt)

`trace.py` is a recursive descent from the crt0, the IRQ vector and the three code-pointer
tables in data (0x0202FCF4: 3 handlers, 0x0202FD00: the IRQ table, 9 entries, DMA'd to
0x030014C0; 0x02030140: 4 handlers), plus `push {.., lr}` prologues in the bytes nothing
reaches. It reads agbcc switches (`ldr =table; add; ldr; mov pc`) and treats a `bl` to a
label of the same function more than 2 KB away as agbcc's long branch (fn_02029344,
fn_0202A204, fn_0202BC9C use them; taking them for calls had split fn_0202A204 into 8
fake functions). `mksyms.py` splits libgcc's `_call_via_rN` table, names what is proven
and marks what nothing reaches.

- **191 symbols**: 181 traced functions (176 Thumb, 5 ARM) with `_call_via` split into 16.
  157 are reachable; 34 are dead (1,406 B): 20 small Thumb helpers (sound/VRAM setters
  next to their live siblings), 12 unused `_call_via_rN`, and 3 ARM routines at
  0x0202EDB0-0x0202F068 (a sample mixer's inner loops: s16 -> s8 clip, `mla` mixing,
  a shift/accumulate) that nothing calls or copies.
- **Code / data**: 0x020258C0-0x0202F3EE is code: 33,574 B of instructions, 5,576 B of
  literal pools and 6 switch tables. 0x0202F3EE-0x02030598 (4,522 B) is data: the
  record-size table (0x0202F3F0: 26, 24, 16, 12 words), tables, the IRQ/handler tables,
  "G4SE" (0x0202FCC8). 0x02025800-0x020258C0 is the second GBA header.
- `disasm.py` writes the annotated listing (`build/gba/all.s`: labels, literal values with
  names, IO register names, callers) the C is written from.

## Compiler

Evidence, all from the bytes:

- **GCC 2.9x for Thumb, `-mthumb-interwork`** for the program: high registers saved with
  `mov r7, sl; mov r6, sb; mov r5, r8; push {r5-r7}`; returns `pop {r0}; bx r0`; register
  moves as `adds rD, rS, #0`; bit clears as `movs rX, #n; rsbs rX, rX, #0; ands` (~(n-1));
  literal pools after each unconditional branch; switches as absolute word tables read
  with `mov pc, rX`; out-of-range branches as `bl` (GCC 2.9x's Thumb far jump, which is
  why those functions save lr). This is the compiler Nintendo's AGB SDK shipped (GCC 2.9,
  the base of pret's agbcc). There are no strings that would date the build, so agbcc vs
  the SDK's own GCC 2.9-arm build is not settled.
- **libgcc of the same GCC**: Thumb `lib1funcs.asm` `__divsi3`, `__modsi3`, `__udivsi3`,
  `__umodsi3`, `__div0` (`mov pc, lr`) and `_call_via_r0`..`lr` (16 x `bx rN; nop`).
- **newlib `memcpy`** (0x0202F390; the word loop when both pointers are aligned and len >=
  16), compiled without interworking (`pop {r4, r5, pc}`).
- **AGB SDK**: crt0 (stacks 0x03007FA0 / 0x03007E00, IRQ vector at 0x03007FFC) and its
  priority-ordered ARM IRQ dispatcher `intr_main` (serial first, then V-blank, ...); SWI
  wrappers `CpuFastSet`, `CpuSet`, `LZ77UnCompVram`, `RegisterRamReset` (`svc n; bx lr`).

## Building and verifying

- `tools/build.py` compiles `src/*.c` with arm-none-eabi-gcc 14.2 (`-mthumb -mcpu=arm7tdmi
  -O2`; ARM GNU Toolchain in ~/.local/opt) and links it at 0x02008400 in EWRAM (after the
  stub; nothing writes there). Functions without C resolve to their original addresses
  (`.thumb_set` from symbols.txt); globals resolve through `ram.ld` to the original
  addresses, so RAM stays comparable. In a copy of the original image every `bl` and code
  pointer to a function the C defines is redirected, and the original entry becomes
  `b .` (a missed path hangs). `--only a,b` swaps in just those (per-function testing).
- `tools/harness.py` runs headless mGBA (built from dolphin/Externals/mGBA with
  `-DBUILD_HEADLESS=ON`, in build/mgba; `tools/harness/mgbashim.c` is a ctypes API over
  libmgba) with a scripted GameCube on the JOY bus, sent as Dolphin's integrated mGBA
  does (`GBASIOJOYSendCommand`). The GameCube side follows fn_80300E1C: GBAReset, the
  game code, the disc id, the 32-byte session packet, the tick echo, then once a frame
  the record words and the key word. After each command the GBA runs until its serial
  handler has acknowledged it, so the exchange follows the program, not fixed timing.
  `harness.py compare SCENARIO` runs the original and the C build on the same stream and
  compares EWRAM, IWRAM, palette, VRAM, OAM and the IO registers at the same point of
  every frame (line 16, where the program waits for the next record), and every link
  word either side sent. Not compared: the code ranges, the stacks, live IO bits.
- The boot: `GBAJoyBoot` needs the GBA BIOS (no BIOS file here; mGBA's HLE BIOS has no
  JOY boot, and Dolphin's integrated mGBA also loads the BIOS for it). The harness loads
  client_thread.bin as a multiboot image instead, patched as the game patches it (game
  code, checksum, tick) plus the boot mode the BIOS would leave at 0xC4 (1, JOY bus).

## Not committed

The binary, the unpacked image and anything extracted from them; run
`tools/extract.py <client_thread.arc> build/gba` to produce them.
