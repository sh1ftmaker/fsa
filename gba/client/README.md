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

## Map (tools/trace.py, recursive descent; first pass)

185 functions (183 Thumb, 2 ARM), 34 KB of code, 5.5 KB of literal pools and switch
tables, 4.9 KB not yet classified (mostly data after the code). 92 are reached from the
entry, 20 only through code pointers in data, and 71 only by their `push {.., lr}` prologue
(no reference found yet: dead SDK/library code, or reached through tables not decoded
yet). `bl` inside a function is often agbcc's long branch, not a call.

## Compiler

The startup and IRQ code is the Nintendo AGB SDK's; the Thumb code (push/mov r8-r10
saves, `pop {r0}; bx r0` returns, `mov pc, rX` switch tables) looks like the SDK's
GCC 2.9x (what pret's agbcc derives from). Not confirmed yet.

## Not committed

The binary, the unpacked image and anything extracted from them; run
`tools/extract.py <client_thread.arc> build/gba` to produce them.
