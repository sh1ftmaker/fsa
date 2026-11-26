/* The client's own sound driver: a small music/sfx sequencer that drives the four GB-style
 * PSG channels (no DMA/direct-sound). Layers, bottom up:
 *   SndChan   one hardware PSG channel (1 square+sweep, 2 square, 3 wave, 4 noise) 0x03000A84
 *   SndTrack  a sequencer track (byte-code cursor, per-track settings, list of its chans) 0x030002A4
 *   SndPlayer a song/sfx slot that owns up to 10 tracks 0x03000C64
 *   command queue (0x03000050) filled by the fn_0202E8xx-fn_0202EAxx setters, drained once per
 *   V-blank by fn_0202ED7C; the data comes from the GameCube ("sound_data", 0x02033000).
 * Names are provisional (from how the fields are used); offsets are checked below. */
#ifndef SOUND_H
#define SOUND_H
#include "gba.h"

#define REG8(o)          (*(vu8 *)REG_ADDR(o))
#define REG_SOUNDBIAS    REG16(0x088)

/* descriptor of the sound_data blob (0x020300C4, in the program image): seven pointers into
 * 0x02033000.. */
typedef struct SoundData {
    const u8 *bank0;          /* +00 offset table the track "bank" ptr comes from (fn_0202E4A8) */
    const u8 *insts;          /* +04 instrument banks (fn_0202D280) */
    const u8 *songs;          /* +08 song table, u32 offsets (fn_0202E5E0) */
    const u8 *sfx;            /* +0C sfx table, u32 offsets (fn_0202E608) */
    const u8 *bankIdx;        /* +10 u16 table used by fn_0202E4A8 */
    const u8 *songPrg;        /* +14 per-song program tables (offsets) */
    const u8 *sfxPrg;         /* +18 per-sfx program tables (offsets) */
} SoundData;

/* One instrument entry as the sequencer reads it (fn_0202D280 / fn_0202D9C0). */
typedef struct SndInst {
    u8 kind;                  /* +0 index into gPsgTypeTbl_02030124 (= PSG channel type 1..4) */
    u8 flags;                 /* +1 bit0 aux table present, bit4 ignore tempo adjust */
    u16 aux;                  /* +2 offset of the aux table, or the duty byte */
    u16 envOfs;               /* +4 offset of the envelope table */
    u8 release;               /* +6 release rate (>>5 = hw step) */
    u8 baseKey;               /* +7 passed to fn_0202D3A8 as the fine offset */
    u8 sweep;                 /* +8 NR10 for channel 1 */
} SndInst;

typedef struct SndEnvPt { s16 time; s16 level; } SndEnvPt;   /* time < 0 ends the table */

/* result of the instrument lookup, 0x14 bytes on the stack of the caller */
typedef struct SndNoteInfo {
    const SndInst *inst;      /* +00 */
    const SndEnvPt *env;      /* +04 */
    const u8 *aux;            /* +08 */
    const u8 *wave;           /* +0C */
    u8 pan;                   /* +10 */
    u8 fixedPan;              /* +11 1 = drum-kit entry: pan above is used, key forced to 0x30 */
    u8 fixedKey;              /* +12 1 = per-key entry: key forced to 0x30 */
    u8 pad[1];
} SndNoteInfo;

struct SndPlayer;
struct SndChan;

typedef struct SndTrack {
    const u8 *pc;             /* +00 byte-code cursor */
    const u8 *bank;           /* +04 sample/bank base (type 0 channels only) */
    struct SndPlayer *player; /* +08 0 = free slot */
    struct SndChan *chans;    /* +0C head of the list of channels it owns */
    u16 lfoDelay;             /* +10 */
    u16 pad12;
    u32 lfoSpeed;             /* +14 default 0x22 */
    u32 lfoDepth;             /* +18 */
    u8 glide;                 /* +1C glide (portamento) pending */
    u8 glideFlags;            /* +1D bit1 up, bit2 keep */
    u8 glideKey;              /* +1E */
    u8 pad1f;
    u16 glideDelay;           /* +20 */
    u16 glideRate;            /* +22 */
    const u8 *stack[3];       /* +24 call stack */
    const u8 **sp;            /* +30 */
    s32 wait;                 /* +34 ticks until the next command */
    u8 pad38[8];
    u16 prog;                 /* +40 */
    u16 sub;                  /* +42 */
    u16 lastLen;              /* +44 */
    u16 lastWait;             /* +46 */
    u8 lastVel;               /* +48 */
    u8 mono;                  /* +49 */
    u8 mute;                  /* +4A */
    u8 pan;                   /* +4B 0x40 = centre */
    u8 f4C;                   /* +4C */
    u8 vol;                   /* +4D */
    u8 expr;                  /* +4E */
    s8 bend;                  /* +4F */
    u8 bendRange;             /* +50 */
    u8 transpose;             /* +51 */
    u8 prio;                  /* +52 */
    u8 tieWait;               /* +53 note commands also consume their length */
} SndTrack;

typedef struct SndChan {
    u8 type;                  /* +00 1..4 */
    u8 state;                 /* +01 0 idle, 1 playing, 2 released */
    u8 pad02[2];
    SndTrack *track;          /* +04 */
    u8 prio;                  /* +08 */
    u8 key;                   /* +09 */
    u8 vel;                   /* +0A */
    u8 pad0b;
    u32 pitch;                /* +0C */
    u32 freqReg;              /* +10 */
    u32 level;                /* +14 */
    u16 gate;                 /* +18 */
    u8 f1A;                   /* +1A */
    u8 fixedPan;              /* +1B */
    u8 pan;                   /* +1C */
    u8 pad1d[3];
    u32 lfoPhase;             /* +20 */
    u32 lfoDelay;             /* +24 */
    const u32 *lfo;           /* +28 -> track.lfoDelay/Speed/Depth */
    u32 glideDelay;           /* +2C */
    u32 glideSteps;           /* +30 */
    u32 glideAcc;             /* +34 */
    s32 glideTotal;           /* +38 */
    s32 glideStep;            /* +3C */
    u32 envCur;               /* +40 */
    s32 envNext;              /* +44 */
    u16 envCount;             /* +48 */
    s16 envStep;              /* +4A */
    const SndEnvPt *envTbl;   /* +4C */
    s8 envIdx;                /* +50 */
    u8 pad51[3];
    const SndInst *inst;      /* +54 */
    u8 release;               /* +58 */
    u8 pad59[3];
    const u8 *sample;         /* +5C type 0 only */
    u32 frame;                /* +60 */
    const u8 *aux;            /* +64 aux table / wave data / duty byte (low byte) */
    u8 pad68[8];
    struct SndChan *prev;     /* +70 */
    struct SndChan *next;     /* +74 */
} SndChan;

typedef struct SndPlayer {
    const u16 *prgTbl;        /* +00 */
    const u8 *song;           /* +04 */
    SndTrack *tracks[10];     /* +08 */
    u16 tempo;                /* +30 */
    s16 tempoAdj;             /* +32 */
    u16 fade;                 /* +34 */
    s16 fadeStep;             /* +36 */
    u16 fadeEnd;              /* +38 */
    u16 fadeCount;            /* +3A */
    u8 flags;                 /* +3C bit0 paused */
    u8 pad3d[3];
    u8 vol40;                 /* +40 */
    u8 vol41;                 /* +41 */
    u8 state;                 /* +42 0 free, 1 playing, 2 fading out */
    u8 mode;                  /* +43 0 song, 1 single sfx track */
    u8 hookFlag;              /* +44 bit0: call the note hook */
    u8 pad45[3];
} SndPlayer;

typedef struct SndCmd {
    u16 cmd;
    u16 pad;
    u32 a;
    u32 b;
} SndCmd;

#define SND_NUM_TRACKS   24
#define SND_NUM_CHANS    4
#define SND_NUM_PLAYERS  20

extern SoundData gSoundDataDesc_020300C4;
extern const u16 gBgmTbl_020300E0[];
extern const u32 gSfxTbl_020300E4[];
extern const u8 gPsgTypeTbl_02030124[];
extern const SndEnvPt gEnvHold_0203012C[];
extern const u8 gWaveVolTbl_02030138[];
extern void (*const gCmdHandlers_02030140[4])(SndCmd *);
extern const u16 gPsgFreqTbl_02030150[];
extern const u8 gNoiseTbl_02030240[];
extern const u32 gBendTbl_020302B8[];
extern const s8 gLfoTbl_02030498[];

extern s16 gBgmCur_03000000;
extern u8 gBgmState_03000002;
extern s16 gSfxCur_03000008[5];
extern u8 gSfxPend_03000014[5];
extern u8 gSfxRepeat_0300001C[5];
extern u8 gSfxF21_03000021, gSfxF22_03000022, gSfxF23_03000023;
extern SndInst gSynthInst_03000028;
extern const u8 *gWaveCache_03000030;
extern void (*gNoteHook_03000048)(SndTrack *, u32 key, u32 vel, u32 len);
extern void (*gCmdHook_0300004C)(SndTrack *, u32 arg);
extern SndCmd gQueue_03000050[];
extern SndCmd *gQRead_03000284, *gQWrite_03000288, *gQCommit_0300028C, *gQEnd_03000290;
extern const SoundData *gSoundData_03000294;
extern SndTrack gTracks_030002A4[SND_NUM_TRACKS];
extern SndChan gChans_03000A84[SND_NUM_CHANS];
extern SndPlayer gPlayers_03000C64[SND_NUM_PLAYERS];

/* original-address helpers the C does not replace */
void fn_0202F374(void *p, u32 n);

void fn_0202CE04(void);
void fn_0202CE1C(void);
void fn_0202CE30(u8 x);
void fn_0202CE48(void);
void fn_0202CE5C(void);
void fn_0202CE70(void);
void fn_0202CE8C(void);
void fn_0202CED4(u16 idx);
void fn_0202CF04(u16 idx);
void fn_0202CF18(void);
void fn_0202CF24(u16 frames);
s16 fn_0202CF3C(void);
void fn_0202CF60(void);
void fn_0202CF90(void);
void fn_0202CFF8(void);
void fn_0202D07C(u16 id);
u32 fn_0202D1A8(u16 id);
void fn_0202D1DC(const SoundData *sd);
void fn_0202D24C(void);
void fn_0202D250(void);
void fn_0202D264(void);
void fn_0202D280(SndTrack *t, u8 key, SndNoteInfo *out);
void fn_0202D35C(void);
u32 fn_0202D3A8(const SndChan *c, u8 key, u8 fine);
u8 fn_0202D3FC(u16 x);
void fn_0202D418(SndChan *c);
u32 fn_0202D488(SndChan *c, u32 wide);
u32 fn_0202D598(SndChan *c);
void fn_0202DCCC(SndChan *c, u8 env);
void fn_0202DB8C(SndChan *c);
void fn_0202DC60(SndChan *c);
SndChan *fn_0202DE2C(u8 type, u8 prio);
void fn_0202D72C(void);
void fn_0202DE70(void);
SndTrack *fn_0202DE9C(void);
void fn_0202DEC4(SndTrack *t, SndPlayer *p, const u8 *code);
void fn_0202DF80(SndTrack *t);
void fn_0202DFB0(SndTrack *t);
u32 fn_0202DFC8(SndTrack *t);
void fn_0202D9C0(SndTrack *t, u8 key, u8 vel, u32 len);
void fn_0202E438(SndTrack *t, SndChan *c);
void fn_0202E454(SndTrack *t, SndChan *c);
u32 fn_0202E480(SndTrack *t);
void fn_0202E4A8(SndTrack *t, u32 prog);
void fn_0202E4DC(void);
void fn_0202E510(SndPlayer *p);
void fn_0202E550(void);
void fn_0202E5E0(u32 player, u32 idx);
void fn_0202E608(u32 player, u32 idx, u32 track);
void fn_0202E634(u32 idx, const u8 *song, const u16 *prg);
void fn_0202E6BC(u32 idx, const u8 *song, const u16 *prg, u32 track);
void fn_0202E728(u32 idx);
void fn_0202E764(u32 idx, u32 frames);
void fn_0202E79C(u32 idx, u8 paused);
u32 fn_0202E7C0(u32 idx);
void fn_0202E7D4(void);
void fn_0202E7FC(void);
SndCmd *fn_0202E83C(void);
void fn_0202E878(void);
void fn_0202E88C(u16 player, u16 song);
void fn_0202E8B0(u32 player, u16 idx, u16 track);
void fn_0202E8D8(u16 player, u16 frames);
void fn_0202E8FC(u16 player, u8 paused);
void fn_0202E920(u32 mask, u16 frames);
void fn_0202E940(u32 mask, u8 paused);
void fn_0202E964(u16 player, s16 adj);
void fn_0202E988(u16 player, u8 v);
void fn_0202E9AC(u16 player, u8 v);
void fn_0202E9D0(u32 player, u32 mask, u8 v);
void fn_0202E9F8(u32 player, u32 mask, u8 v);
void fn_0202EA20(u32 player, u32 mask, u8 range, u8 bend);
void fn_0202EA50(u32 player, u32 mask, u8 v);
void fn_0202EA78(u8 v);
void fn_0202EA98(u8 v);
void fn_0202EAB8(u32 fn, u32 arg);
void fn_0202EAD8(u32 fn);
void fn_0202EAF4(u32 fn);
void fn_0202EB10(SndCmd *c);
void fn_0202EBA4(SndCmd *c);
void fn_0202ECC0(SndCmd *c);
void fn_0202ED30(SndCmd *c);
void fn_0202ED7C(void);
#endif
