Sound driver verification (sound.c), run from the worktree root with FSA_DISC set.
Needs one harness.py change: EXCLUDE (0x02030140, 0x02030150) - build.py patches the code
pointers of the sound command handler table, which is in the compared data area.
  python3 gba/client/tools/sound_verify/getsd.py      -> sd.bin (the real sound_data, from the boot scenario)
  python3 gba/client/tools/sound_verify/multi.py 4000 1,2,3     real sound_data, requests poked at line 16
  CMDS=1 ...   also poke queue commands;  SYNTH=n [NOWAVE=1] ...  fuzzed bank + byte-code tracks
Compares IWRAM 0x03000000-0x03001204 and the PSG registers every frame, orig vs C (--only list
= every function of 0x0202CE04-0x0202ED7C in only.txt). Run from a directory holding sd.bin,
only.txt, gba/client/tools on the path; the scripts were developed in a private copy of the tree.
