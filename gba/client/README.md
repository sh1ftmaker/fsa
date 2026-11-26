# GBA client (client_thread.bin)

The program the GameCube game JoyBoots onto each linked GBA
(`startGbaClients_803007D0`, src/game/tu_803006E8.cpp). Phase 1, a functional C
decompilation that behaves like the original in headless mGBA, is complete: every live
function the program compiled from C is in `src/`, and 10 of 12 scenarios compare
identical with all of it swapped in (results below; the other two differ in timing-bound
register and matrix values, see Open items). Phase 2 is byte matching.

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

- **192 symbols** (187 Thumb, 5 ARM; libgcc's `_call_via` table split into 16).
  158 are live; 34 are dead (1,406 B): 20 small Thumb helpers (sound/VRAM setters next to
  their live siblings), 11 unused `_call_via_rN`, and 3 ARM routines at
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

## Source

| file | what |
|---|---|
| `src/main.c` | init (fn_020265A4), the main loop (fn_02026890), the record parser (fn_02025F78), the V-blank handler |
| `src/link.c` | the JOY-bus serial IRQ: handshake, record and key words, link reset, CRC-8 |
| `src/gfx1_file.c` | received files into buffers / VRAM, DISPCNT and blend shadows, screen effects |
| `src/gfx1_sprite.c` | the OBJ side: player marks and the 38-entry sprite table into OAM, affine matrices, player characters |
| `src/gfx1_bg.c` | the room grids into BG2 / BG3 maps, scroll, the per-line wave, animated BG characters |
| `src/gfx2_bg.c` | the 64 gimmick slots that rewrite BG metatiles |
| `src/gfx2_hud.c` | the HUD and the timer |
| `src/gfx2_msg.c` | the message window and text renderer |
| `src/gfx2_yaz0.c` | the streaming Yaz0 decoder |
| `src/sound.c` | the PSG sound driver |

Headers in `include/` (`client.h` record, link and state structs; `gba.h` registers and
SWIs). Globals and data tables are `extern` at their original addresses (`ram*.ld`): the
C has no `.data` or `.bss` of its own, so the RAM layout is the original's.

## Building and verifying

- `tools/build.py` compiles `src/*.c` with arm-none-eabi-gcc 14.2 (`-mthumb -mcpu=arm7tdmi
  -O2`; ARM GNU Toolchain in ~/.local/opt) and links the code at 0x08010000, in a cartridge
  ROM the harness maps for the C build (it reads as open bus elsewhere, so the program
  still sees no cartridge). EWRAM has no free room: the Yaz0 output window at 0x02007000
  takes up to 35 KB and once overwrote C code linked at 0x02008400. Functions without C
  resolve to their original addresses (`.thumb_set` from symbols.txt); globals resolve
  through `ram*.ld`. In a copy of the original image every code pointer to a function the
  C defines is redirected, and every `bl` goes through a 16-byte veneer placed in a dead
  original body; an entry without a veneer becomes `b .` (a missed path hangs).
  `--only a,b` swaps in just those functions.
- `tools/harness.py` runs headless mGBA (built from dolphin/Externals/mGBA with
  `-DBUILD_HEADLESS=ON` in build/mgba; `tools/harness/mgbashim.c` is a ctypes API over
  libmgba) with a scripted GameCube on the JOY bus, sent as Dolphin's integrated mGBA does
  (`GBASIOJOYSendCommand`). The GameCube side follows fn_80300E1C: GBAReset at frame 3,
  the game code, the disc id, the 32-byte packet, the tick echo, then once a frame the
  record words and the key word. Each command runs the GBA until its serial handler has
  acknowledged it.
- **Exchange only while the program waits.** On a fixed frame clock, from line 162 the
  GBA runs until it is in its wait loop (original 0x02026D10-0x02026D26; the C build's
  `wait_for_record`, range from build.py's `wait.txt`), by line 226; the record exchange and
  the snapshot happen there. So no serial IRQ lands in the middle of other work, where the
  build's speed would decide what it sees.
- **Busy frames.** If the original is not waiting by line 226 (a frame of heavy BG or
  sprite work), the GameCube sends nothing that frame and the C build gets the same
  schedule; it may take up to 100 lines into the next frame. "The C build was still busy
  where the original waited" is reported as a difference.
- **V-blank-cut frames.** Work on a record that a V-blank interrupts reads V-blank
  counters (the spin angle, the BG scroll buffer) at a point that depends on code speed.
  Where either build is not in its wait loop at line 159, the next two snapshots are not
  compared. Frames 0-6 are not compared either (init bakes its own V-blank count into an
  affine OAM entry; the C init is faster).
- `harness.py compare SCENARIO [--frames N] [--only a,b] [--all]` runs both builds on the
  same stream and compares EWRAM, IWRAM, palette, VRAM, OAM and the IO registers at every
  snapshot, every key word and every link word. Not compared: the original code range,
  patched pointers and their IWRAM copies, the stacks, live IO bits (VCOUNT, timers, JOY
  registers, IF, DISPSTAT flags, HOFS while the H-blank wave runs, moving DMA sources).
- `harness.py cover SCENARIO [--only a,b]`: per function, the % of its halfwords the
  original executes (literal pools count as not executed, so 60-90 % is a fully run
  function; one halfword at a function's end is the stepping's pipeline offset, not a call).
- `harness.py run SCENARIO`: per frame the record kind sent and the key word answered.
- `harness.py shot SCENARIO FRAME[,FRAME...] OUTDIR [--build orig|c]`: PNGs of the screen
  at those snapshot frames (`OUTDIR/SCENARIO_BUILD_FRAME.png`; the C build runs on the
  original's schedule). The screenshots below are made with
  `harness.py shot overworld 1233,1333,1533,1850 build/gba/shots` and
  `harness.py shot hud 1380 build/gba/shots` (plus `--build c`); they are rendered from game
  data, so they stay in build/ and are not committed. Each C build PNG is byte-identical
  to the original's.
- `tools/scenarios.py` holds the GameCube streams (`python3 tools/scenarios.py` lists them).
  They follow what the GameCube builds (tu_80301CD0.cpp, cls_804AA8B8) and read the files
  from the game's own archives at run time ($FSA_DISC). The **poke** scenarios (gimmick,
  msgx, hud) also write RAM the GameCube cannot reach, identically in both builds, to drive
  code no record stream reaches yet; that is weaker evidence than a record stream.
- `tools/sound_verify/`: the sound driver's own poke-driven checks (real sound_data and
  fuzzed banks and tracks, 20+ seeds x 3000-5000 frames, IWRAM and PSG registers every frame).
- The boot: `GBAJoyBoot` needs the GBA BIOS (mGBA's HLE BIOS has no JOY boot), so the
  harness loads client_thread.bin as a multiboot image, patched as the game patches it
  (game code, checksum, tick) plus the boot mode the BIOS would leave at 0xC4 (1, JOY bus).

### Results (all C swapped in, 2026-11-26)

| scenario | what | frames | result | not compared (busy / V-blank-cut) |
|---|---|---|---|---|
| idle | kind 9 every frame | 120 | identical, 3,145 link words | 0 / 0 |
| keys | every key pattern, the key word's CRC | 407 | identical, 10,888 | 0 / 0 |
| boot | the 11-file boot set, Yaz0, ack 2 | 1000 | identical, 24,913 | 0 / 0 |
| boot_resend | a lost file end, resent after 60 frames | 100 | identical, 2,413 | 0 / 0 |
| sound | sound requests 0x11, 1..0x10, 0x12 | 1250 | identical, 31,163 | 0 / 0 |
| msg | kinds 9 / 13, messages, a resent end, 24/16/12-word records | 1300 | identical, 31,321 | 0 / 0 |
| stage | boot set, stage files, room grids, 200 views | 1420 | identical, 35,038 | 15 / 42 |
| overworld | boot set, stage, overworld views, a message | 1960 | identical, 48,788 | 5 / 6 |
| gimmick (poke) | views with the 64 gimmick slots poked | 1560 | identical, 38,788 | 5 / 6 |
| hud (poke) | views with the HUD numbers poked | 1470 | identical, 36,438 | 9 / 31 |
| view | 600 views, every phase, effects 1-3, a room change | 2060 | BG2VOFS differs by 2 in frames 1425-1454 and 1834-1848; RAM, VRAM, OAM identical | |
| msgx (poke) | messages with every control code | 1700 | IWRAM differs at frames 1119, 1181, 1229 (OAM buffer affine slot 24) | |

The core and graphics functions were also run alone (`--only`) and compared identical
where their scenarios run them; the sound driver has its own checks (tools/sound_verify).

### Per-function status

Of the 158 live functions, 142 are C (fn_0202F374, a byte-wise clear the sound driver
calls, is in src/lib.c: verified, sound, 92 %); the other 16 stay the original: crt0_start,
intr_main (ARM, runs from its IWRAM copy), the SWI wrappers CpuFastSet, CpuSet,
LZ77UnCompVram, RegisterRamReset, libgcc (__divsi3, __modsi3, __udivsi3, __umodsi3,
__div0, _call_via_r0/r1/r2/r7; C code uses the toolchain's libgcc) and newlib memcpy.

- **Verified (120 with fn_0202F374)**: run by a scenario that compares identical, 60 % or more of the
  halfwords.
- **Covered only partly (15)**, best % of halfwords in an identical scenario: AgbMain 57,
  fn_02025A8C 54, fn_02025F0C 57, fn_02027830 31 (window wipe),
  fn_02029344 30 (grid 1 to map), fn_0202B770 9, fn_0202BC9C 47, fn_0202C780 22 (message
  glyphs, choices; msgx runs more), fn_0202D280 47, fn_0202D598 47, fn_0202DFC8 58,
  fn_0202E7FC 56, fn_0202E878 50, fn_0202EB10 47, fn_0202EBA4 31 (sound).
- **Run only by msgx (1)**: fn_0202BC58 (the choice cursor).
- **Never run (6)**: fn_02027DDC (the unused IRQ slots), fn_0202D24C (an empty function),
  fn_0202E79C, fn_0202ECC0, fn_0202ED30 (sound), fn_0202F078 (HardReset after 30 link
  resets without a cartridge).
- **Dead (34)**: nothing calls them. 20 have C anyway (fn_02029214, fn_0202CE30,
  fn_0202CE48, fn_0202CE5C, fn_0202CF60, fn_0202D1A8, fn_0202E8FC-fn_0202EAF4: sound queue
  setters); 3 ARM mixer loops and 11 `_call_via_rN` stay as they are.

## The link protocol

### Record format

The GameCube packs records with MWCC's MSB-first bitfields (cls_804AA858Sub11C) and sends
them byte for byte; the GBA reads each 4-byte transfer little-endian, so record byte k =
bits 8k..8k+7 of the GBA's word, and GCC's LSB-first bitfields (`RecordHead` etc. in
`client.h`) list each byte's fields in reverse.

- **Size**: 26/24/16/12 words = `gRecordWords_0202F3F0[byte 3 & 3]` (by the number of
  linked GBAs).
- **Word 0**: byte 0 checksum = sum of bytes 8..end (a mismatch sets
  `Record_030046C0.valid` 0x030046ED to 0 and the record is ignored); byte 1 low nibble
  link bits (State 0x42-0x45), high nibble `mMask` (State 0x46 bits 0-3); byte 2 bits 0-1
  player (0x030046EC), bits 2-4 `mValid` = layer - 7 in a sub-area, else 0 (State 0x32),
  bit 5 `field_0x2_5` (State 0x48 bit 1), bits 6-7 phase (0x030046EA, +1 every record);
  byte 3 bits 0-1 size select, bits 2-3 screen effect (-> fn_02027624), bits 4-7 kind.
- **Word 1, by phase** (`fillRecordHeader_803085A4`): bits 0-4 a sound request in every
  phase (State 0x39 keeps the largest until fn_020270F0 plays it). Phases 0/2: max life
  ((v+1)*4 -> 0x37), life in quarter hearts (7 bits -> 0x35), bit 15 (phase 0 ->
  0x03005820, phase 2 -> 0x48 bit 7), the choice (2 bits -> 0x38), a 14-bit counter
  (rupees / force gems + 5000 -> 0x22 as counter - 5000). Phases 1/3: a timer t = bits
  8-11 << 1 | bit 7 (t > 20: 0x24 = t - 20 and 0x48 bit 6 cleared; else 0x24 = t, bit 6
  set); in views byte 6 the players' 2-bit states, byte 7 squash / blend bits. Phase 1:
  bits 5-6 -> 0x47 bits 0-1, the item (bits 12-15, 15 = none) -> 0x34. Phase 3: bit 15 ->
  0x48 bit 2 (the HUD bit), bit 14 -> 0x49 bit 4, bits 12-13 wave mode, bits 5-6 -> 0x47
  bits 2-3 at the next view.
- **Kind 5, the view** (kind 14: the same for a GBA whose player is not taking part):
  words 2-5 the four player marks (id low 8, y 8, x 9 bits, id high 2, a scroll bit, a
  scroll nibble; x 0x180 / y 0xE0 = hidden). scrollX = m0.scroll << 5 | m0.bit << 4 |
  m1.scroll, scrollY likewise from marks 2-3 (0x030046E4 / E6). Mark 1's bit = the message
  window is up (0x03002560); mark 3's bit = the room view is on (0x030046EE, see Answers
  5). Words 6..n-2: sprite words (id low 8, y 8, x 9, id high 2, spin, 2x scale, kind 3
  bits) fill one half of the 38-entry table at 0x030058A0 (entries 0-18 in even phases,
  19-37 in odd ones; unused entries x = 0x180). The last word: the layer mask word ->
  0x03003898 (even) / 0x03001424 (odd), the gimmick on/off bits.
- **Kind 9** (game mode 7 or game root `field_0x4c` 11 / 12) and **13** (otherwise, and
  before the game state reaches 4; `fn_8030801C`): only words 0-1 and the two scroll bits; kind 13 also clears the item (-> HUD off), 0x36
  and 0x03002560 and resets the message window (fn_0202C614).

### Files (kinds 6-8, ack 2)

Kind 6 is the header: byte 8 compressed flag (0 raw, 1 Yaz0) -> 0x030044A0, word 3 the
destination -> 0x030014B0; the write pointer 0x03002F28 = 0x02000200, size 0x03001214 =
0, sequence 0x03005824 = phase. Kinds 7 / 8 carry n - 2 data words and must have phase =
(seq + 1) & 3, otherwise fn_02025DB0 resets the link (the GameCube reconnects). Yaz0 files
are inflated while they stream (fn_0202CCC4, output window 0x02007000) and copied to the
destination; kind 8 is the last chunk and fn_02026DA0 finishes the file and sets ack 2.
Destinations: 0xAAAAAAAA starts the boot set (fn_020273B0), 0xFFFFFFFF ends it (State 0x47
bit 7 cleared; until then fn_0202724C leaves DISPCNT at OBJ | BG1, the TV picture); 0x05000001 / 0x05000201 the BG / OBJ
palette buffers A (0x03004D10 / 0x030044B0, copied to buffers B 0x03001540 / 0x03001220);
0x05000002 / 0x05000202 the B buffers (the GameCube never sends these); 0x0600C000 /
0x0600E000 the room grids that fn_020292D8 / fn_02029344 turn into BG maps; anything
else is a plain copy. The ack goes out in byte 0 of the key word; the GameCube waits 60
frames for ack 2, then sends the file again from the header.

### Messages (kinds 10-12, ack 3)

Kind 10 starts (seq = phase; State 0x49 bits 6-7 and 0x4A bit 0 cleared); kind 11 must
carry seq + 1 and come before the end, else the link resets; kind 12 ends (right
sequence, or seq 0xFF = a repeated end): ack 3 and 0x49 bit 6 (message open). The
characters are 16-bit codes appended at 0x030025A0 (128 halfwords, count 0x03005898); a
first code 0xFFFF starts the buffer again. The GameCube waits 40 frames for ack 3, then
sends the whole message again.

### Key word and handshake

The key word (GBA order): byte 0 the ack (1 none, 2 file, 3 message); bytes 1-2 the keys
(KEYINPUT inverted, 10 bits) with bit 15 from State 0x4A bit 0 (the message page is
complete); byte 3 a CRC-8 (polynomial 0xCD) of bytes 1-2 (fn_02025A1C).

Handshake: after a JOY reset the GBA answers with its game code; the disc id must equal it
(status 0x30); word 4 asks for the 8-word packet {boot mode, port, cartridge byte 0xB2, 1,
boot tick, echo, cartridge game code, ...}; the tick word echoed back = connected. Once
connected, word 2 announces a new packet from the GameCube (the GBA sends it back); word 3
is refused (link reset). 30 JOY resets fewer than 3 IRQs apart with no cartridge ->
HardReset (SWI 0x26, fn_0202F078).

## Sound

A small sequencer on the four PSG channels only (no Direct Sound, no DMA): SOUNDCNT_L
0xFF77, SOUNDCNT_H 0x0E. fn_0202D1DC initialises it; fn_0202D250 runs each V-blank:
fn_0202ED7C drains the command queue (0x03000050, 46 x 12 B), fn_0202E550 ticks players and
tracks, fn_0202D72C writes the PSG registers. 20 players (0x48 B at 0x03000C64; 0-3 sound
effects, 4 music), 24 tracks (0x54 B at 0x030002A4: a byte-code cursor, volume / pan /
expression / bend / transpose / priority, glide, LFO, a 3-deep call stack), 4 channels
(0x78 B at 0x03000A84). sound_data (0x02033000, descriptor 0x020300C4) holds instrument
banks, envelopes, 16-byte waves, duty sequences, one song (BGM 0, 6 tracks) and 16 sound
effects. Requests (word 1 bits 0-4): 0x11 starts BGM 0, 0x12 fades it out over 60 frames,
1-0x10 play a sound effect (table 0x0202FCD0), others nothing. Kept as the original:
fn_0202D488 reads through a NULL track pointer (the BIOS area) when a wave channel is
released after its track ended.

## Answers for the port

These answer "What the native rebuild guesses" in fsaport-deluxe/docs/GBA-CLIENT.md.

### The screen's layers

| layer | registers (init, fn_020265A4) | holds |
|---|---|---|
| BG1 | 0xD400: priority 0, map 0x0600A000, 512 x 512 | left half (screen block 20, BG1HOFS 0): the program's own picture, a TV and "LOOK AT THE TV SCREEN !" (LZ77 map 0x0202FB3C, 0x800 B; 96 characters 0x0202F3FC at 0x06006000; palette 0x0202F93C; map rows 11-13 in palette 6 + port, fn_020264F8). Right half (screen block 21, BG1HOFS 0x100): empty except the timer digits fn_0202B1CC writes there |
| BG0 | 0x1201: priority 1, map 0x06009000 | the HUD and the message window, built in the map copy 0x03003CA0 and copied each V-blank |
| BG2 | 0xD842: priority 2, map 0x0600C000, 512 x 512, mosaic | the room grid sent to 0x0600C000 |
| BG3 | 0xDC43: priority 3, map 0x0600E000, 512 x 512, mosaic | the room grid sent to 0x0600E000 |
| OBJ | priority 2 or 3 | marks and sprite table |

fn_0202724C picks the layers each record (addresses are State_030014F0 0x030014F0):

- BG2 + BG3 (+ OBJ) only when the record was a kind-5 view with mark 3's bit
  (0x030046B0) and the HUD bit (0x48 bit 2) is set; otherwise both are off.
- BG0 exactly when the HUD bit is set. The HUD bit is word 1 bit 15 of phase-3 records and
  is cleared on every record whose item (phase 1, 0x34) is 15 and by kind 13.
- BG1: if 0x03005820 (phase 0 bit 15) is set: BG1HOFS 0 and on unless the message window
  is up (0x03002560), OBJ on. Else if State 0x48 bit 1 (header `field_0x2_5`), 0x47 bits
  0-1 == 3, or the HUD bit is clear: BG1HOFS 0, on (the TV picture). Else if the timer is
  not in the HUD (t > 20): BG1HOFS 0x100, on. Else BG1 off.

### 1. The overworld

On the GameCube, `fn_80306A94` for a player at layer < 8 sends kind 5 with `mValid` 0;
all four marks are hidden (`getPlayerLayer(layer) < 8`); sprite words only for sprites
registered on the player's own layer (`fn_803066F0` / `fn_803064A8`; the port sees none);
mark 3's bit is `fn_8022F5B0(layer)` (`mLayer >= 8`) && !layer flag 2, so 0; the mask word
is layer 8's. Word 1 runs through its phases as everywhere: life, max life, counter and
choice in phases 0/2, the item in phase 1 (`lbl_80529DEC.field_0xf8`, sent only while
`lbl_8053ACD0 || fn_80379F84()`, else 15), and in phase 3 bit 15 = `!fn_802DEBF8() &&
!fn_802DEBA0()` (or `fn_80379F84()`) (clear only on stages 8-3, 9-3 and 13+ with game root `field_0x7f` set).
The timer is sent only at layer >= 8, so it is 0 on the overworld.

The client then shows (scenario `overworld`, identical in both builds):

- **Normal play: the HUD alone.** Mark 3's bit 0 turns BG2/BG3 off; the HUD bit is set and
  the item is not 15, so BG0 shows the HUD (fn_0202B4AC) and BG1 is off: hearts, the
  counter and the item box over the backdrop (BG palette entry 0). OBJ is on with nothing
  in it. `build/gba/shots/overworld_orig_1233.png`.
- **Item 15** (outside `lbl_8053ACD0`), **kind 13**, or **phase 3 bit 15 clear**: no HUD,
  BG1HOFS 0: the TV picture alone (`overworld_orig_1333.png`).
- **Header `field_0x2_5`** (game root `field_0x4c` 9, `field_0x80`, or a pending message
  whose window state is outside 1-5): the HUD over the TV picture (`overworld_orig_1533.png`).
  The same with phase 0 bit 15 (`fn_80379F84()`), which also stops the HUD redraw.
- **A message** (an NPC on the overworld): the window over the HUD's lower half
  (`overworld_orig_1850.png`).

The HUD (fn_0202B4AC, BG0; hearts and digits in palette 1): the item box at columns 26-29, rows 0-3, its icon
from 0x0202FDC4 by item; ten heart cells at row 1 from column 2 (full 0x132B, 3/2/1
quarters 0x132C-0x132E, empty 0x132F; cells past max life blank); at row 2 from column 1
the counter icon 0x132A and up to four digits (0x1320 + d, clamped to 9999, leading zeros
blank, 0x134B minus before the first digit when negative). The timer (State 0x24, 1-2
digits, fn_0202B1CC): in the HUD at column 14, row 4 when t <= 20, else on BG1's right half
two rows above the player's mark, in palette 6 + player. `hud_orig_1380.png` shows the HUD
over a room.

### 2. Messages

The window is BG0 rows 12-19, columns 0-29 of 0x03003CA0 (corners 0x30D / 0x70D / 0xB0D /
0xF0D, top and bottom 0x359 / 0xB59, sides 0x31D / 0x71D): three lines of 28 cells (rows
13-18, columns 1-28), each cell 8 x 16, tiles from 0x34C counting along rows of 16, the
bottom tile 0x10 after the top one. The characters are drawn into those tiles (0x06006980
and 0x06006B80) each frame. It shows when mark 1's bit (0x03002560) is set and only while
BG0 is on (the HUD bit): `msgx` sends its messages with the HUD bit clear, so it renders
them into RAM and VRAM but none is visible; `overworld` shows one.

- **Font**: a code is the byte offset of the glyph's top tile in moji_english_sch
  (0x02038000 + code); the bottom tile is 0x200 bytes later. Glyph rows hold 16 glyphs
  (0x400 bytes); in the English font '0'-'9', 'A'-'F' start at 0x2C00, 'G'-'V' 0x3000,
  'W'-'Z', 'a'-'l' 0x3400, 'm'-'z' 0x3800. Codes above 0x3DE0 draw the blank glyph (offset
  0x1420); the choice cursor is at 0x1560.
- **Control codes**: 0xFFFF start (rewritten to 0xFFFD; a following 0xFFFC opens without
  sound 4); 0xFFF0 newline (rest of the line blank); 0xFFFE last page; 0xFFF1-0xFFF8
  two-cell icons with recolouring; 0xFB01-0xFB04 a colour mode (palette 11-14) until
  0xFB00; 0xFFB0 / 0xFFB2 two choices, 0xFFB1 / 0xFFB3 three; 0xFE00-0xFEBF the choice
  cursors' column and row; 0xFD00-0xFD05 sounds from 0x0202FE38, 0xFD0B sound 1;
  0xFFC0-0xFFCF lines per page; 0xFFD0-0xFFEF a pause of (c - 0xFFD0) / 2 cells.
- **Speed and paging**: one code a frame with sound 10; A (a new press) or an open choice
  shows the rest of the page at once. The client never turns a page itself: when the page
  is full, at 0xFFFE, or past 128 codes or 0x80 steps it sets key word bit 15 (State 0x4A
  bit 0) and stops; the GameCube sends the next page as a new message.
- Nothing is drawn while records 10-12 arrive; the text starts when the end is
  acknowledged (0x49 bit 6). Kept as the original: in colour mode 3 a glyph's bottom tile
  maps colour 10 to 6.

### 3. The sprite table's lifetime

As the rebuild assumes: each view's sprite words replace the half its phase selects
(0-18 even, 19-37 odd), the rest of that half hidden (x 0x180). In addition, after
drawing (fn_02028E7C) kinds 3-7 and kind-2 ids <= 0x44 are hidden at once, so they last
one record; kinds 0-1 and other kind-2 ids stay until replaced. fn_02028140 hides all 38
on kind 13, when the HUD bit is clear, and when the room view goes off.

### 4. Player characters in OBJ VRAM

The client copies player characters itself, 16 x 16 blocks into 16 fixed slots:

- Only player_sob entries are copied (players: fn_02028630; sprite kinds 3-7:
  fn_02028B44). An entry whose OAM priority bits are 2 or 3 takes its characters from
  0x02030000 + tile * 32 (tiles 512+ = player_sch at 0x02034000); priority 3 is treated
  like 2, so there is no third sheet (no `gals_sch`): the tile number alone picks the source.
  Entries with priority 0-1 use OBJ VRAM tiles directly (base sheet 0x06010000, boss sheet
  0x06017000). The enemy SOBs are never copied.
- fn_020285C8 queues the copy (table 0x03005720, 16 slots per OAM buffer, double-buffered
  with the two OAM buffers 0x03001F60 / 0x030038A0) and rewrites the entry's tile: slots
  0-7 -> 0x06010000 + slot * 64, tile slot * 2; slots 8-15 -> 0x06013800 + (slot - 8) *
  64, tile 0x1C0 + (slot - 8) * 2. The V-blank handler copies 64 B and the 64 B one tile
  row (0x400) below: tiles {t, t+1, t+32, t+33} in the 2D mapping. A 17th entry in one
  frame keeps its player_sch tile number, which then points into the base / boss sheets.
- Those slots are base-sheet tiles 0-15, 32-47 and 448-463, 480-495; in
  gb_ch_obj_base_sch they hold eight placeholder 16 x 16 heads each, so the sheet leaves
  room for exactly these 16 copies.
- After drawing the priority is always rewritten: players 2 (sort key > 1 and State 0x47
  bits 2-3 == 0) or 3; enemies 2 (class >= 2) or 3; kinds 3-7 always 3. Palettes: copied
  entries and base tiles 16-25, 48-56 of a player use palette 12 + player (7 when the
  player's `mMask` bit is set).

### 5. Layer order (short)

See the layer table. BG2 (grid 0x0600C000) and BG3 (grid 0x0600E000) are shown together,
whenever the view is on; mark 3's bit is that switch, not an overlay flag for one grid.
Each grid (32 x 32 metatile ids) becomes a 64 x 64-entry map in four screen blocks (BG
size 3; bit 10 of the position the right half, bit 11 the bottom) from bg_a_spl's four
entries per metatile (fn_020292D8 / fn_02029344 via 0x02031000 / 0x0203E000), both
scrolled by the same 9-bit scroll (fn_02029278). OBJ priority 2 draws over BG2, priority 3
between BG2 and BG3. OAM order: the four players sorted by layer (fn_02028210) then y
descending, merged with both table halves by class (fn_0202816C) then y descending; lower
OAM index = in front.

### 6. Sprite effects (short)

Settled. Kinds 4-7: palette 7 -> 12 + (kind & 3). State 0x49 bit 4: palette 10 -> 6.
Spinning sprites use palette 7 and affine matrices 24-27 (3/4 size) or 28-31 (3/2 size
with 2x scale); the angle steps +0x20 of 256 each V-blank (45 degrees, the GameCube's
0.7854 rad). 2x scale: affine double size, matrices 16-19. Kind 2 id + 0x200: the same
frame mirrored vertically. Player stretch while its link bit is set: matrices 4p..4p+3,
width x (1 + sc * 3 / 16); squash: matrices 20-23, half height. Translucency: OBJ
semi-transparent for class-2 enemies, id 0x3CD and players with the blend bit, unless State
0x47 bits 2-3 == 2; default BLDCNT 0x2C40 with EVA 9 / EVB 7 (fn_02027178), 0x3844 with
8/15 or 0/14 by those bits, darken 0xEC.

### 7. Screen effects (short)

Settled. The per-line wave: 160-entry BG3HOFS / BG2HOFS tables 0x02030D80 / 0x02030EC0
fed by H-blank DMA 0 and 3 (wave mode from phase 3 bits 12-13; 5 on layer 1 or with phase 2 bit 15).
Animated BG characters 16-17: four frames saved from characters 16-23 when the stage
characters arrive (0x02030C80), cycled every 10 frames. Header effects 1-3 (fn_02027624):
mosaic (fn_020276A8), a BLDY fade (fn_02027760), a window wipe (fn_02027830); 0x47 bits
0-1 darken the screen with BLDY rising to 16 (BG2 off above 10). BG character rewrites by
gimmicks: 64 slots (positions 0x03002EA0, kinds 0x03001430) rewrite BG metatiles from the
layer mask word's on/off bits (fn_0202A204; kinds 0x16 / 0x17 count 4 bits per group of 4
slots). The client has no `bg_tenso_sch`; how the GameCube fills those slots is open.

### 8. Palettes (short)

The client uses the palettes it is sent, unchanged: buffers A (0x05000001 / 0x05000201)
normally, buffers B (copies of A; before the stage palette arrives, the boot palette
0x0202F93C) on layer 1 (`mValid` 1), with phase 2 bit 15, or until a BG palette arrived.
Effect 4 has its own pair (0x03004700 / 0x03002360; FIXME: who fills them is open).

### 9. Key bit 15, sound, boot tick (short)

Key word bit 15 = the message page is complete (see 2). Sound: see Sound. The boot tick
and the session packet are only echoed; the port number (0x020000C5) picks the TV
picture's palette (6 + port) and the packet's byte 1.

## Open items

- **view, BG2VOFS** (0x0400001A) differs by 2 in frames 1425-1454 and 1834-1848, the room
  changes' file transfers. FIXME (reading, not proven): fn_02029278 writes BG2/3 VOFS in
  V-blank only when a record is done and no files are pending; during a transfer nothing
  rewrites them, so the value is that of the last V-blank before it, and whether that
  V-blank came before or after the main loop finished depends on code speed.
- **msgx, spin matrices**: OAM buffer affine slot 24 (0x03003BA6 / 0x03002266, matrices
  24-27) differs for one frame at 1119, 1181 and 1229. It appears with only the seven
  message functions in C (fn_0202B718, fn_0202B770, fn_0202BC58, fn_0202BC9C, fn_0202C55C,
  fn_0202C614, fn_0202C780), which run before fn_02027DE0 writes the matrices from the
  spin angle the V-blank advances. FIXME: consistent with a race on the angle, not proven.
- Functions covered only partly or never run (above); the gimmick, HUD and choice paths
  rest on poke scenarios.
- Byte matching (phase 2): GCC 2.9x for Thumb (agbcc) on these sources.

## Not committed

The binary, the unpacked image, screenshots and anything extracted from them; run
`tools/extract.py <client_thread.arc> build/gba` to produce the inputs.
