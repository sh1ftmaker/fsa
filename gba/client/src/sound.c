/* The client's own sound driver (0x0202CE04-0x0202ED7C): a byte-code sequencer for the four
 * PSG channels. See include/sound.h for the layers. All functions are global (not static)
 * so tools/build.py can swap them in one by one; names are provisional.
 *
 * Dead code kept as a description, not as C: three hand-written ARM routines follow the
 * driver and nothing calls or copies them (a leftover sample mixer, the PSG-only build never
 * uses it):
 *   fn_0202EDB0(s16 *src, s8 *dst, s16 *end)   16 samples/loop: dst = clip(src >> 7) to s8
 *                                              (round toward zero, saturate at +-127).
 *   fn_0202EED0(s8 *wave, s16 *l, s16 *r, s16 *lEnd, u32 pos, u32 step, s32 volL, s32 volR)
 *       mixes a looping 8-bit sample into stereo s16 buffers: l += volL*s, r += volR*s,
 *       pos (8.8 fixed point) += step; 4x unrolled when the buffer is a multiple of 8
 *       samples; returns pos.
 *   fn_0202EFC8(s16 *acc, s16 *delta, s16 *end, u32 shift)   acc += delta; delta /= 1 << shift
 *       (toward zero), 4 samples per loop: a volume ramp for the mixer.
 */
#include "sound.h"
#include <stddef.h>

#define OFFS(T, f, o) _Static_assert(offsetof(T, f) == (o), #T "." #f)
_Static_assert(sizeof(SndTrack) == 0x54, "SndTrack");
_Static_assert(sizeof(SndChan) == 0x78, "SndChan");
_Static_assert(sizeof(SndPlayer) == 0x48, "SndPlayer");
_Static_assert(sizeof(SndCmd) == 0xC, "SndCmd");
OFFS(SndTrack, sp, 0x30);
OFFS(SndTrack, wait, 0x34);
OFFS(SndTrack, prog, 0x40);
OFFS(SndTrack, tieWait, 0x53);
OFFS(SndChan, glideDelay, 0x2C);
OFFS(SndChan, envCur, 0x40);
OFFS(SndChan, envIdx, 0x50);
OFFS(SndChan, inst, 0x54);
OFFS(SndChan, frame, 0x60);
OFFS(SndChan, aux, 0x64);
OFFS(SndChan, prev, 0x70);
OFFS(SndPlayer, tempo, 0x30);
OFFS(SndPlayer, flags, 0x3C);
OFFS(SndPlayer, vol40, 0x40);
OFFS(SndPlayer, hookFlag, 0x44);

/* the aux field holds either a pointer or (low byte only) a duty/noise value */
#define AUX_BYTE(c) (*(const u8 *)&(c)->aux)
/* the program's own libgcc division routines (the build must not pull in libgcc's: it would
 * clash with the originals at 0x0202F0D4 / 0x0202F23C) */
extern s32 fn_0202F0D4(s32 n, s32 d);
/* libgcc's __divsi3 at 0x0202F0D4 is not in symbols.txt; give it a Thumb symbol of its own */
__asm__(".global fn_0202F0D4\n\t.thumb_set fn_0202F0D4, 0x0202F0D4");
#define sdiv(n, d) fn_0202F0D4((s32)(n), (s32)(d))
extern u32 __udivsi3(u32 n, u32 d);

#define RD16(p) (*(const u16 *)(p))
#define RD32(p) (*(const u32 *)(p))
#define PLAYER_FLAG_PAUSED 1
#define CHAN_IDLE     0
#define CHAN_PLAYING  1
#define CHAN_RELEASED 2

/* ---------------------------------------------------------------- top level */

void fn_0202CE04(void)
{
    fn_0202D1DC(&gSoundDataDesc_020300C4);
    fn_0202CF90();
    fn_0202CE70();
}

/* called every V-blank after the commands were handled */
void fn_0202CE1C(void)
{
    fn_0202CFF8();
    fn_0202CE8C();
    fn_0202E878();
}

/* FIXME(dead, unverified) */
void fn_0202CE30(u8 x)
{
    fn_0202E940(0xFFFFE, x);
}

/* FIXME(dead, unverified) */
void fn_0202CE48(void)
{
    fn_0202E920(0xFFFFF, 0);
}

/* FIXME(dead, unverified) */
void fn_0202CE5C(void)
{
    fn_0202E920(0x7FFFF, 0);
}

void fn_0202CE70(void)
{
    gBgmState_03000002 = 0;
    gBgmCur_03000000 = -1;
}

/* background music state: 1 = just started, 2 = running, 3 = fading out; back to 0 when
 * player 4 (the music player) is done */
void fn_0202CE8C(void)
{
    u8 st = gBgmState_03000002;

    if (st == 1) {
        if (fn_0202E7C0(4) != 0)
            gBgmState_03000002 = 2;
    } else if (st > 1 && st <= 3) {
        if (fn_0202E7C0(4) == 0) {
            gBgmState_03000002 = 0;
            gBgmCur_03000000 = -1;
        }
    }
}

/* start background music `idx` unless it is already the current one */
void fn_0202CED4(u16 idx)
{
    if (fn_0202CF3C() != idx) {
        fn_0202E88C(4, (u8)gBgmTbl_020300E0[idx]);
        fn_0202CF04(idx);
    }
}

void fn_0202CF04(u16 idx)
{
    gBgmState_03000002 = 1;
    gBgmCur_03000000 = idx;
}

void fn_0202CF18(void)
{
    gBgmState_03000002 = 3;
}

/* fade the music out over `frames` */
void fn_0202CF24(u16 frames)
{
    fn_0202E8D8(4, frames);
    fn_0202CF18();
}

/* current music index, -1 when none */
s16 fn_0202CF3C(void)
{
    if (gBgmState_03000002 != 0)
        return gBgmCur_03000000;
    return -1;
}

/* FIXME(dead, unverified) */
void fn_0202CF60(void)
{
    s16 cur = fn_0202CF3C();

    if (cur >= 0 && (gBgmTbl_020300E0[cur] & 0x100))
        fn_0202E964(4, 0);
}

void fn_0202CF90(void)
{
    u16 fill;
    int i;

    for (i = 0; i <= 4; i++) {
        gSfxPend_03000014[i] = 0;
        gSfxRepeat_0300001C[i] = 0;
    }
    gSfxF21_03000021 = 0;
    gSfxF22_03000022 = 0;
    gSfxF23_03000023 = 0;
    fill = 0xFFFF;
    CpuSet(&fill, gSfxCur_03000008, CPU_SET_FILL | 5);
}

/* per frame: free the sfx slot of every player that has finished */
void fn_0202CFF8(void)
{
    int i;

    if (gSfxF21_03000021 == 1) {
        gSfxF22_03000022++;
        if (gSfxF22_03000022 > 0x46) {
            gSfxF21_03000021 = 0;
            gSfxF22_03000022 = 0;
            gSfxF23_03000023 = 0;
        }
    } else {
        gSfxF22_03000022 = 0;
    }
    for (i = 0; i <= 4; i++) {
        if (gSfxPend_03000014[i] != 0) {
            gSfxPend_03000014[i] = 0;
        } else if (fn_0202E7C0(i) == 0) {
            gSfxCur_03000008[i] = -1;
            gSfxRepeat_0300001C[i] = 0;
        }
    }
}

/* priority of an sfx table word: bit 26 = 2, else 1 unless bit 25 is set */
static u32 sfxPrio(u32 w)
{
    if (w & 0x4000000)
        return 2;
    return 1 & ~(w >> 25);
}

/* play sound effect `id` (index into the table at 0x020300E4). Word layout (FIXME(layout)):
 * bits 0-15 sound number, 16-23 player, 25 / 26 priority, 28 "don't restart if already
 * playing". */
void fn_0202D07C(u16 id)
{
    u32 w = gSfxTbl_020300E4[id];
    u32 ch = (w >> 16) & 0xFF;
    u32 vol = 0x80;
    s16 cur = gSfxCur_03000008[ch];

    if (cur != -1) {
        u32 old;

        if ((w & 0x10000000) && id == cur)
            return;
        old = gSfxTbl_020300E4[cur];
        if (sfxPrio(w) < sfxPrio(old))
            return;
        if (w == old) {
            if (gSfxRepeat_0300001C[ch] > 0x96)
                vol = 0x10;
            else
                gSfxRepeat_0300001C[ch]++;
        } else {
            gSfxRepeat_0300001C[ch] = 0;
        }
    }
    if (id == 3) {                  /* sfx 3 is rate limited: at most 3 more within 0x46 frames */
        if (gSfxF21_03000021 == 1) {
            if (gSfxF22_03000022 <= 0x45) {
                if (gSfxF23_03000023 <= 2)
                    gSfxF23_03000023++;
                else
                    vol = 0x10;
            } else {
                gSfxF21_03000021 = 0;
                gSfxF23_03000023 = 0;
            }
            gSfxF22_03000022 = 0;
        } else {
            gSfxF21_03000021 = 1;
        }
    }
    fn_0202E8B0(ch, 0, (u16)w);
    gSfxCur_03000008[ch] = id;
    gSfxPend_03000014[ch] = 1;
    fn_0202E9F8(ch, 1, (u8)vol);
}

/* FIXME(dead, unverified): is sfx `id` the one its player is playing? */
u32 fn_0202D1A8(u16 id)
{
    u32 ch = (gSfxTbl_020300E4[id] & 0xFF0000) >> 16;

    return gSfxCur_03000008[ch] == id;
}

/* ---------------------------------------------------------------- init */

void fn_0202D1DC(const SoundData *sd)
{
    gSoundData_03000294 = sd;
    REG8(0x084) = 0;
    REG8(0x084) = 0x80;                 /* master sound enable */
    REG_SOUNDCNT_L = 0xFF77;
    REG8(0x082) = 0x0E;
    REG_SOUNDBIAS = (REG_SOUNDBIAS & 0x3FFF) | 0x4000;
    REG16(0x060) = 8;
    REG16(0x062) = 0xF000;
    fn_0202E7FC();
    fn_0202D264();
    fn_0202D35C();
    fn_0202DE70();
    fn_0202E4DC();
}

void fn_0202D24C(void)
{
}

/* the V-blank sound work: commands, then the sequencers, then the PSG registers */
void fn_0202D250(void)
{
    fn_0202ED7C();
    fn_0202E550();
    fn_0202D72C();
}

/* the synthetic instrument used for "per-key note" entries (kind 0x11) */
void fn_0202D264(void)
{
    SndInst *i = &gSynthInst_03000028;

    i->kind = 0;
    i->flags = 0;
    i->aux = 0;
    i->envOfs = 0;
    i->release = 0;
    i->baseKey = 0x30;
}

/* ---------------------------------------------------------------- instrument lookup */

void fn_0202D280(SndTrack *t, u8 key, SndNoteInfo *out)
{
    const SoundData *sd = gSoundData_03000294;
    const u16 *prgTbl = t->player->prgTbl;
    const u8 *insts = sd->insts;
    const u8 *bank = insts + RD32(insts + prgTbl[t->prog] * 4);
    const u8 *ent = bank + RD16(bank + t->sub * 2);
    const u8 *p;
    const SndInst *inst;
    u8 kind;

    out->fixedPan = 0;
    out->fixedKey = 0;
    kind = ent[0];
    if (kind & 0xF0) {
        if (kind == 0x10) {             /* drum kit: 4-byte entries per key */
            p = bank + RD16(ent + 2);
            p += (u8)(key - ent[4]) * 4;
            out->fixedPan = 1;
            out->pan = p[2];
            out->inst = (const SndInst *)(bank + RD16(p));
            out->env = (const SndEnvPt *)(bank + RD16((const u8 *)out->inst + 4));
        } else if (kind == 0x11) {      /* one u16 per key: the aux value */
            p = bank + RD16(ent + 2);
            gSynthInst_03000028.aux = RD16(p + key * 2);
            out->inst = &gSynthInst_03000028;
            out->env = gEnvHold_0203012C;
            out->fixedKey = 1;
        } else if (kind == 0x12) {      /* key ranges: {max key, ?, u16 inst} */
            p = bank + RD16(ent + 2);
            while (key > p[0])
                p += 4;
            out->inst = (const SndInst *)(bank + RD16(p + 2));
            out->env = (const SndEnvPt *)(bank + RD16((const u8 *)out->inst + 4));
        }
        /* FIXME: any other kind leaves out->inst unset (the original reads the stack) */
    } else {
        out->inst = (const SndInst *)ent;
        out->env = (const SndEnvPt *)(bank + RD16(ent + 4));
    }
    inst = out->inst;
    if (inst->kind == 3)
        out->wave = bank + RD16(ent + 2);
    if (inst->flags & 1)
        out->aux = bank + inst->aux;
}

/* ---------------------------------------------------------------- channels */

void fn_0202D35C(void)
{
    int i;

    gWaveCache_03000030 = 0;
    for (i = 0; i < SND_NUM_CHANS; i++) {
        gChans_03000A84[i].state = 0;
        gChans_03000A84[i].track = 0;
    }
    for (i = 0; i < SND_NUM_CHANS; i++)
        gChans_03000A84[i].type = i + 1;
}

/* pitch value for a key: PSG frequency register (types 1-3), noise index (type 4) */
u32 fn_0202D3A8(const SndChan *c, u8 key, u8 fine)
{
    int x = (s16)(key + 0x30 - fine);
    u16 idx;

    if (x < 0)
        idx = 0;
    else if (x > 0x77)
        idx = 0x78;
    else
        idx = x;
    if (c->type == 0)
        return gBendTbl_020302B8[idx];
    if (c->type != 4)
        return gPsgFreqTbl_02030150[idx];
    return (s16)idx;
}

u8 fn_0202D3FC(u16 x)
{
    if (x > 0x77)
        x = 0x77;
    return gNoiseTbl_02030240[x];
}

/* envelope: linear segments {time, level}; steps to the next one when the counter runs out */
void fn_0202D418(SndChan *c)
{
    if (c->envCount == 0) {
        s8 idx = c->envIdx;
        s32 t;

        c->envCur = c->envNext;
        c->envIdx = idx + 1;
        if (c->envTbl[c->envIdx].time < 0)
            c->envIdx = idx;
        c->envNext = c->envTbl[c->envIdx].level;
        c->envCount = c->envTbl[c->envIdx].time;
        c->envStep = c->envNext - c->envCur;
        t = (s16)c->envStep;
        c->envStep = sdiv(t, c->envCount);
    }
    c->envCur += c->envStep;
    c->envCount--;
}

/* hardware envelope byte for the channel this frame (volume<<4 | direction<<3 | step), or 8
 * while the envelope is still running; for the wave channel a volume step 0-4 */
u32 fn_0202D488(SndChan *c, u32 wide)
{
    u32 v = c->vel;
    int done = (c->envCount == 0);
    SndTrack *t;
    SndPlayer *p;
    u32 lo, hi, r;

    fn_0202D418(c);
    if (!done)
        return 8;
    /* FIXME(original bug): a wave channel released after its track ended (state 2) still has
     * track == 0 here, so these reads go to the BIOS area. The result is open-bus garbage
     * that depends on the code being executed, so the release fade of such a channel cannot
     * be reproduced bit for bit (verified: only this case differs). */
    if (wide)
        v <<= 1;
    v <<= 15;
    t = c->track;
    v = (v * t->vol) >> 14;
    v = (v * t->expr) >> 7;
    p = t->player;
    v = (v * p->vol40) >> 7;
    v = (v * p->vol41) >> 8;
    v = v * p->fade;
    if (c->type == 3) {
        v >>= 15;
        v = (v * c->envCur) >> 22;
        c->level = v;
        v = (v * 5) >> 7;
        if (v > 4)
            v = 4;
        return (u8)v;
    }
    v >>= 15;
    c->level = v;
    lo = (v * c->envCur) >> 25;
    if (lo & ~0xFu)
        lo = 15;
    c->level = (c->level * c->envNext) >> 25;
    if (c->level & ~0xFu)
        c->level = 15;
    hi = c->level;
    if (hi == lo)
        return (u8)((lo << 4) | 8);
    {
        u32 steps = (u16)(c->envCount + 15);
        int diff = (int)hi - (int)lo;

        if (diff < 0)
            diff = -diff;
        steps = (u16)sdiv(steps, diff);
        if (steps == 0)
            return (u8)((lo << 4) | 8);
        if (steps & 0xFFF8)
            steps = 7;
        r = (u8)((lo << 4) | steps);
        if (lo < hi)
            r |= 8;
        return r;
    }
}

/* pitch (frequency register) this frame: glide, then pitch bend, then LFO. PSG registers
 * count down, so for types 1-4 the maths is done on 0x800 - reg. */
u32 fn_0202D598(SndChan *c)
{
    u32 reg = c->pitch;
    SndTrack *t = c->track;
    s32 bend;
    u32 f;
    const u32 *lfo;

    if (c->glideDelay) {
        c->glideDelay--;
    } else if (c->glideSteps) {
        c->glideAcc += c->glideStep;
        c->glideSteps--;
        if (c->glideSteps == 0)
            c->glideAcc = c->glideTotal;
    }
    reg += c->glideAcc;

    bend = t->bend;
    if (bend != 0) {
        if (bend > 0) {
            f = bend * gBendTbl_020302B8[t->bendRange + 0x30] + 0x400000;
            if (c->type == 0) {
                reg = (reg * (f >> 7)) >> 15;
            } else {
                reg = __udivsi3((0x800 - reg) << 22, f);
                reg = 0x800 - reg;
            }
        } else {
            f = -bend * gBendTbl_020302B8[t->bendRange + 0x30] + 0x400000;
            if (c->type == 0) {
                reg = __udivsi3(reg << 15, f >> 7);
            } else {
                reg = ((0x800 - reg) * (f >> 7)) >> 15;
                if (reg <= 0x7FF)
                    reg = 0x800 - reg;
                else
                    reg = 0;
            }
        }
    }

    lfo = c->lfo;
    if (lfo[2] != 0) {
        if (c->lfoDelay == 0) {
            u32 depth = lfo[2];
            s8 v = gLfoTbl_02030498[c->lfoPhase >> 1];

            if (c->type == 0) {
                if (v >= 0) {
                    reg += (v * reg * depth) >> 19;
                } else {
                    u32 d = ((-v * depth) >> 3) + 0x10000;
                    reg = __udivsi3(reg << 12, d) << 4;
                }
            } else {
                u32 r;

                if (v >= 0) {
                    r = __udivsi3((0x800 - reg) << 19, v * depth + 0x80000);
                } else {
                    r = ((0x800 - reg) * (-v * depth + 0x80000)) >> 19;
                }
                reg = 0x800 - r;
            }
            c->lfoPhase += lfo[1];
            if ((c->lfoPhase >> 1) > 0xFF)
                c->lfoPhase -= 0x200;
        } else {
            c->lfoDelay--;
        }
    }
    return reg;
}

/* ---------------------------------------------------------------- per-frame PSG update */

/* write the registers of a freshly started channel; `env` is the envelope byte */
void fn_0202DCCC(SndChan *c, u8 env)
{
    u8 duty;

    switch (c->type) {
    case 1:
        REG8(0x060) = c->inst->sweep;
        REG16(0x064) = c->pitch | 0x8000;
        REG8(0x063) = env;
        if (c->inst->flags & 1)
            duty = c->aux[2];
        else
            duty = AUX_BYTE(c);
        REG8(0x062) = duty << 6;
        REG16(0x064) = c->pitch | 0x8000;
        break;
    case 2:
        REG8(0x069) = env;
        REG16(0x06C) = c->pitch | 0x8000;
        REG8(0x068) = AUX_BYTE(c) << 6;
        break;
    case 3:
        if (c->aux != gWaveCache_03000030) {
            REG8(0x070) = 0;
            CpuSet(c->aux, (void *)REG_ADDR(0x090), 8);
            gWaveCache_03000030 = c->aux;
        }
        REG8(0x070) = 0xC0;
        REG16(0x074) = c->pitch | 0x8000;
        REG8(0x073) = gWaveVolTbl_02030138[env];
        REG8(0x072) = 0;
        break;
    case 4: {
        u8 noise;
        u8 flag;

        REG8(0x079) = env;
        noise = fn_0202D3FC((u16)c->pitch);
        if (c->inst->flags & 1)
            flag = c->aux[2];
        else
            flag = AUX_BYTE(c);
        if (flag != 0)
            noise |= 8;
        REG8(0x07C) = noise;
        REG8(0x07D) = 0x80;
        REG8(0x078) = 0;
        break;
    }
    }
}

/* release a channel: start the hardware release envelope (or, for the wave channel, a software
 * fade), unlink it from its track */
void fn_0202DB8C(SndChan *c)
{
    SndTrack *t;
    u32 env;
    u16 freq;

    if (c->state != CHAN_PLAYING)
        return;
    t = c->track;
    if (t->mono)
        return;
    freq = c->freqReg;
    if (c->type == 3) {
        c->state = CHAN_RELEASED;
    } else {
        u32 step = c->release >> 5;

        env = step ? (u8)(step | (c->level << 4)) : 0;
        switch (c->type) {
        case 1:
            REG8(0x063) = env;
            REG16(0x064) = freq | 0x8000;
            REG8(0x062) = REG8(0x062) & 0xC0;
            break;
        case 2:
            REG8(0x069) = env;
            REG16(0x06C) = freq | 0x8000;
            REG8(0x068) = REG8(0x068) & 0xC0;
            break;
        case 4:
            REG8(0x079) = env;
            REG8(0x07D) = 0x80;
            break;
        }
        c->state = CHAN_IDLE;
        t = c->track;
    }
    if (!c->fixedPan)
        c->pan = t->pan;
    fn_0202E454(t, c);
}

/* silence a channel at once */
void fn_0202DC60(SndChan *c)
{
    if (c->state == CHAN_IDLE)
        return;
    switch (c->type) {
    case 1:
        REG8(0x063) = 8;
        REG8(0x065) = 0xC0;
        break;
    case 2:
        REG8(0x069) = 8;
        REG8(0x06D) = 0xC0;
        break;
    case 3:
        REG8(0x070) = 0;
        break;
    case 4:
        REG8(0x079) = 8;
        REG8(0x07D) = 0xC0;
        break;
    }
    fn_0202E454(c->track, c);
    c->state = CHAN_IDLE;
}

/* take PSG channel `type` for a note of priority `prio`; 0 if a higher-priority note holds it */
SndChan *fn_0202DE2C(u8 type, u8 prio)
{
    SndChan *c = &gChans_03000A84[type - 1];

    if (c->state == CHAN_PLAYING && prio < c->prio)
        return 0;
    if (c->state != CHAN_IDLE)
        fn_0202DC60(c);
    c->state = CHAN_PLAYING;
    c->prio = prio;
    return c;
}

/* all four channels: pick up this frame's pitch/volume and write the PSG registers */
void fn_0202D72C(void)
{
    int i;

    for (i = 0; i < SND_NUM_CHANS; i++) {
        SndChan *c = &gChans_03000A84[i];
        u32 freq, pan, env;
        u32 duty;
        u32 sb, mask;
        const SndInst *inst;

        if (c->state == CHAN_PLAYING && c->gate == 0)
            fn_0202DB8C(c);
        if (c->state == CHAN_IDLE)
            continue;
        if (c->state == CHAN_PLAYING) {
            freq = fn_0202D598(c);
            c->freqReg = freq;
            pan = c->fixedPan ? c->pan : c->track->pan;
        } else {
            freq = c->freqReg;
            pan = c->pan;
        }
        env = (u8)fn_0202D488(c, pan != 0x40);
        sb = (u8)(c->type - 1);
        mask = 0x11 << sb;
        if (pan == 0x40)
            REG8(0x081) = (REG8(0x081) & (u8)~mask) | mask;
        else if (pan < 0x40)
            REG8(0x081) = (REG8(0x081) & (u8)~mask) | (0x10 << sb);
        else
            REG8(0x081) = (REG8(0x081) & (u8)~mask) | (1 << sb);

        if (c->state == CHAN_PLAYING) {
            if (c->frame == 0) {
                fn_0202DCCC(c, env);
                c->frame = 1;
                c->gate--;
                continue;
            }
            c->frame++;
            c->gate--;
        } else if (c->type == 3) {
            u32 v;

            c->level = ((0xE6 + c->release) * c->level) >> 9;
            v = c->level;
            if (pan != 0x40)
                v <<= 1;
            v = (v * 5) >> 7;
            if (v == 0) {
                fn_0202DC60(c);
            } else {
                if (v > 4)
                    v = 4;
                REG8(0x073) = gWaveVolTbl_02030138[(u8)v];
            }
            continue;
        }

        inst = c->inst;
        if (inst->flags & 1) {
            const u8 *p = c->aux;
            u32 n = RD16(p);

            duty = c->frame < n ? p[c->frame + 2] : p[n + 1];
        } else {
            duty = 0xFF;
        }

        switch (c->type) {
        case 1:
            if (env != 8) {
                REG8(0x063) = env;
                REG16(0x064) = freq | 0x8000;
            } else if (inst->sweep == 8) {
                REG16(0x064) = freq;
            }
            REG8(0x062) = REG8(0x062) & 0xC0;
            if (duty != 0xFF)
                REG8(0x062) = duty << 6;
            break;
        case 2:
            if (env != 8) {
                REG8(0x069) = env;
                REG16(0x06C) = freq | 0x8000;
            } else {
                REG16(0x06C) = freq;
            }
            REG8(0x068) = REG8(0x068) & 0xC0;
            if (duty != 0xFF)
                REG8(0x068) = duty << 6;
            break;
        case 3:
            REG16(0x074) = (REG16(0x074) & 0x4000) | freq;
            if (env != 8)
                REG8(0x073) = gWaveVolTbl_02030138[env];
            break;
        case 4:
            if (env != 8) {
                REG8(0x079) = env;
                REG8(0x07D) = 0x80;
            }
            if (duty != 0xFF) {
                u8 v = fn_0202D3FC((u16)freq);

                if (duty != 0)
                    v |= 8;
                REG8(0x07C) = v;
            } else {
                REG8(0x07C) = (REG8(0x07C) & 8) | fn_0202D3FC((u16)freq);
            }
            break;
        }
    }
}

/* ---------------------------------------------------------------- tracks */

void fn_0202DE70(void)
{
    int i;

    for (i = 0; i < SND_NUM_TRACKS; i++) {
        gTracks_030002A4[i].player = 0;
        gTracks_030002A4[i].chans = 0;
    }
}

/* a free track slot, or 0 */
SndTrack *fn_0202DE9C(void)
{
    SndTrack *t;

    for (t = gTracks_030002A4; t <= &gTracks_030002A4[SND_NUM_TRACKS - 1]; t++) {
        if (t->player == 0)
            return t;
    }
    return 0;
}

/* start track `t` of player `p` at byte code `code` */
void fn_0202DEC4(SndTrack *t, SndPlayer *p, const u8 *code)
{
    if (t == 0)
        return;
    if (t->player != 0)
        fn_0202DFB0(t);
    t->wait = 0;
    t->mono = 0;
    t->mute = 0;
    t->pc = code;
    t->player = p;
    t->chans = 0;
    fn_0202E4A8(t, 0);
    t->pan = 0x40;
    t->lfoDelay = 0;
    t->lfoSpeed = 0x22;
    t->lfoDepth = 0;
    t->glide = 0;
    t->glideFlags = 0;
    t->glideKey = 0;
    t->glideDelay = 0;
    t->glideRate = 0;
    t->vol = 0x80;
    t->expr = 0x80;
    t->bend = 0;
    t->bendRange = 2;
    t->transpose = 0;
    if (p->mode == 1) {
        t->prio = 0xC;
        t->f4C = 0x7F;
        t->tieWait = 1;
    } else {
        t->prio = 3;
        t->f4C = 0;
        t->tieWait = 0;
    }
    t->lastLen = 0x7F;
    t->lastVel = 0x7F;
    t->lastWait = 0;
    t->sp = t->stack;
}

/* release every channel the track holds (mono mode is lifted meanwhile so they really release) */
void fn_0202DF80(SndTrack *t)
{
    SndChan *c;
    u8 mono;

    if (t == 0)
        return;
    mono = t->mono;
    t->mono = 0;
    c = t->chans;
    while (c != 0) {
        SndChan *next = c->next;

        fn_0202DB8C(c);
        c = next;
    }
    t->mono = mono;
}

void fn_0202DFB0(SndTrack *t)
{
    if (t != 0) {
        fn_0202DF80(t);
        t->player = 0;
    }
}

/* Track byte code (read by fn_0202DFC8; times are in 150ths of a tick, a note or wait of
 * length n lasts n ticks at the default tempo 150, one tick per V-blank):
 *   00-5F          note: key, with the previous length and velocity
 *   60-BF          note: key = op - 0x60, then length (varlen), velocity
 *   C0 / C1 n      wait the previous / a new length
 *   C2 n  C3 n  C4 n   instrument sub-index / pan (0x40 = centre) / channel priority
 *   C5 / C6        mono (all notes reuse one channel) / poly
 *   C7 n           program (instrument bank) number
 *   C8 / C9        notes also wait their own length / do not (default: C8 for sfx, C9 for songs)
 *   CA n           call the command hook (0x0300004C) with n
 *   D0-DF k r [d]  glide to key k (rate r, bit 0: delay d follows, bit 1 up, bit 2 keep)
 *   E0 n  E1 n  E2 n  E3 n   track volume / pitch bend / bend range / byte +0x4C
 *   E4 varlen      tempo (per player)
 *   E5 n  E6 n  E7 n  LFO delay / speed / depth
 *   E8             glide off          E9 n  transpose          EA n  player volume
 *   F0 lo hi       jump               F4 lo hi  call (3 deep)   F8 i lo hi  start track i
 *   FF             return, or end of the track
 * Offsets are relative to the song data. */

/* the sequencer: run track `t` for one tick. Returns 0 while it goes on, 1 if the track is
 * empty, 2 after its end command. */
u32 fn_0202DFC8(SndTrack *t)
{
    SndPlayer *p;

    if (t == 0 || (p = t->player) == 0)
        return 1;
    if (p->flags & PLAYER_FLAG_PAUSED) {
        fn_0202DF80(t);
        return 0;
    }
    for (;;) {
        u32 cmd, len, vel, key;

        if (t->wait > 0) {
            t->wait -= p->tempo;
            t->wait -= p->tempoAdj;
            return 0;
        }
        cmd = *t->pc++;
        if (cmd <= 0xBF) {                          /* note */
            if (cmd <= 0x5F) {                      /* reuse the last length/velocity */
                len = t->lastLen;
                vel = t->lastVel;
                key = cmd;
            } else {
                len = fn_0202E480(t);
                t->lastLen = len;
                vel = *t->pc++;
                t->lastVel = vel;
                key = (u8)(cmd - 0x60);
            }
            len *= 0x96;
            if (gNoteHook_03000048 != 0 && (p->hookFlag & 1))
                gNoteHook_03000048(t, key, vel, len);
            else
                fn_0202D9C0(t, key, vel, len);
            if (t->tieWait == 1)
                t->wait += len;
        } else if (cmd == 0xC0) {                   /* wait, same as last time */
            t->wait += t->lastWait * 0x96;
        } else if (cmd == 0xC1) {                   /* wait */
            len = fn_0202E480(t);
            t->lastWait = len;
            t->wait += (u16)len * 0x96;
        } else if ((cmd & 0xF0) == 0xD0) {          /* glide to a key */
            t->glideFlags = cmd & 0xF;
            t->glideKey = t->transpose + *t->pc++;
            t->glideRate = *t->pc++;
            if (t->glideFlags & 1)
                t->glideDelay = *t->pc++;
            else
                t->glideDelay = 0;
            t->glide = 1;
        } else if (cmd - 0xC2 <= 0x3D) {
            switch (cmd) {
            case 0xC2: t->sub = *t->pc++; break;
            case 0xC3: t->pan = *t->pc++; break;
            case 0xC4: t->prio = *t->pc++; break;
            case 0xC5:
            case 0xC6:
                fn_0202DF80(t);
                t->mono = (cmd == 0xC5);
                break;
            case 0xC7: {
                u32 prog = *t->pc++;

                fn_0202E4A8(t, prog);
                break;
            }
            case 0xC8: t->tieWait = 1; break;
            case 0xC9: t->tieWait = 0; break;
            case 0xCA:
                if (gCmdHook_0300004C != 0) {
                    u32 arg = *t->pc++;

                    gCmdHook_0300004C(t, arg);
                } else {
                    t->pc++;
                }
                break;
            case 0xE0: t->vol = *t->pc++; break;
            case 0xE1: t->bend = *t->pc++; break;
            case 0xE2: t->bendRange = *t->pc++; break;
            case 0xE3: t->f4C = *t->pc++; break;
            case 0xE4: p->tempo = fn_0202E480(t); break;
            case 0xE5: t->lfoDelay = *t->pc++; break;
            case 0xE6: t->lfoSpeed = *t->pc++; break;
            case 0xE7: t->lfoDepth = *t->pc++; break;
            case 0xE8: t->glide = 0; break;
            case 0xE9: t->transpose = *t->pc++; break;
            case 0xEA: p->vol40 = *t->pc++; break;
            case 0xF0: {                            /* jump */
                u32 off = t->pc[0] | t->pc[1] << 8;

                t->pc += 2;
                t->pc = p->song + off;
                break;
            }
            case 0xF4: {                            /* call */
                u32 off = t->pc[0] | t->pc[1] << 8;

                t->pc += 2;
                *t->sp++ = t->pc;
                t->pc = p->song + off;
                break;
            }
            case 0xF8: {                            /* start another track of the player */
                u32 idx = *t->pc++;
                u32 off = t->pc[0] | t->pc[1] << 8;
                SndTrack *n;

                t->pc += 2;
                if (p->tracks[idx] == 0) {
                    n = fn_0202DE9C();
                    p->tracks[idx] = n;
                } else {
                    n = p->tracks[idx];
                    fn_0202DFB0(n);
                }
                fn_0202DEC4(n, p, p->song + off);
                if (n != 0) {   /* FIXME: the original writes through a null n too */
                    n->bank = t->bank;
                    n->prog = t->prog;
                    n->sub = t->sub;
                    n->pan = t->pan;
                    n->f4C = t->f4C;
                    n->vol = t->vol;
                    n->expr = t->expr;
                    n->prio = t->prio;
                    n->bend = t->bend;
                    n->bendRange = t->bendRange;
                    n->transpose = t->transpose;
                }
                break;
            }
            case 0xFF:                              /* end / return */
                if (t->sp == t->stack) {
                    fn_0202DFB0(t);
                    return 2;
                }
                t->pc = *--t->sp;
                break;
            }
        }
    }
}

/* ---------------------------------------------------------------- note on */

void fn_0202D9C0(SndTrack *t, u8 key, u8 vel, u32 len)
{
    SndPlayer *p = t->player;
    u8 origKey = key;
    SndNoteInfo info;
    SndChan *c;
    const SndInst *inst;
    u32 tempo;

    if (t->mute)
        return;
    key = (u8)(key + t->transpose);
    fn_0202D280(t, key, &info);
    inst = info.inst;
    if (inst->flags & 0x10)
        tempo = p->tempo;
    else
        tempo = p->tempoAdj + p->tempo;
    len = __udivsi3(len, tempo);
    if (t->mono && t->chans != 0) {
        c = t->chans;
    } else {
        c = fn_0202DE2C(gPsgTypeTbl_02030124[inst->kind], t->prio);
        if (c == 0)
            return;
        fn_0202E438(t, c);
        c->key = origKey;
        c->frame = 0;
        c->lfo = (const u32 *)&t->lfoDelay;
        c->lfoPhase = 0;
        c->lfoDelay = t->lfoDelay;
        c->envTbl = info.env;
        c->envCur = 0;
        c->envNext = 0;
        c->envCount = 0;
        c->envIdx = -1;
        c->release = inst->release;
        c->inst = inst;
    }
    c->fixedPan = info.fixedPan;
    if (info.fixedPan) {
        key = 0x30;
        c->pan = info.pan;
    } else if (info.fixedKey) {
        key = 0x30;
    }
    c->vel = vel;
    c->level = 0;
    c->gate = len;
    c->f1A = t->f4C;
    c->pitch = fn_0202D3A8(c, key, inst->baseKey);
    if (t->glide == 0) {
        fn_0202F374(&c->glideDelay, 0x14);
    } else {
        u32 target = fn_0202D3A8(c, t->glideKey, inst->baseKey);

        c->glideDelay = t->glideDelay;
        c->glideSteps = (len * t->glideRate) >> 8;
        if (t->glideFlags & 2) {
            c->glideTotal = target - c->pitch;
        } else {
            c->glideTotal = c->pitch - target;
            c->pitch = target;
        }
        c->glideStep = sdiv(c->glideTotal, c->glideSteps);
        if (t->glideFlags & 4)
            t->glideKey = key;
        else
            t->glide = 0;
        c->glideAcc = 0;
    }
    if (c->type == 0) {
        c->sample = t->bank + RD32(t->bank + inst->aux * 4);
    } else if (c->type == 3) {
        c->aux = info.wave;
    } else if (inst->flags & 1) {
        c->aux = info.aux;
    } else {
        *(u8 *)&c->aux = (u8)inst->aux;
    }
    if (len == 0)
        fn_0202DB8C(c);
}

/* ---------------------------------------------------------------- channel list */

/* add channel `c` to track `t`'s list (if it is not on one already) */
void fn_0202E438(SndTrack *t, SndChan *c)
{
    SndChan *head;

    if (c->track == 0) {
        c->track = t;
        c->prev = 0;
        head = t->chans;
        c->next = head;
        t->chans = c;
        if (head != 0)
            head->prev = c;
    }
}

void fn_0202E454(SndTrack *t, SndChan *c)
{
    SndChan *n;
    SndChan *pv;

    if (c->track == 0)
        return;
    c->track = 0;
    n = c->next;
    if (n != 0)
        n->prev = c->prev;
    pv = c->prev;
    if (pv != 0)
        pv->next = c->next;
    else
        t->chans = c->next;
}

/* variable-length number: one byte, or two when bit 7 of the first is set (15 bits) */
u32 fn_0202E480(SndTrack *t)
{
    u32 v = *t->pc++;

    if (v & 0x80) {
        v = (v & 0x7F) << 8;
        v |= *t->pc++;
    }
    return v;
}

/* select program `prog` for a track and find its bank */
void fn_0202E4A8(SndTrack *t, u32 prog)
{
    const SoundData *sd = gSoundData_03000294;
    u32 x;

    t->prog = prog;
    t->sub = 0;
    x = t->player->prgTbl[prog];
    x = RD16(sd->bankIdx + x * 2);
    t->bank = sd->bank0 + RD32(sd->bank0 + x * 4);
}

/* ---------------------------------------------------------------- players */

void fn_0202E4DC(void)
{
    int i, j;

    for (i = 0; i < SND_NUM_PLAYERS; i++) {
        gPlayers_03000C64[i].state = 0;
        for (j = 9; j >= 0; j--)
            gPlayers_03000C64[i].tracks[j] = 0;
    }
}

void fn_0202E510(SndPlayer *p)
{
    p->flags &= ~PLAYER_FLAG_PAUSED;
    p->tempo = 0x96;
    p->tempoAdj = 0;
    p->vol40 = 0x80;
    p->vol41 = 0x80;
    p->fade = 0x8000;
    p->fadeStep = 0;
    p->fadeCount = 0;
    p->fadeEnd = 0;
    p->hookFlag = 0;
}

/* per frame: fades, then run every track; a player with no live track stops */
void fn_0202E550(void)
{
    int i;

    for (i = 0; i < SND_NUM_PLAYERS; i++) {
        SndPlayer *p = &gPlayers_03000C64[i];
        int busy;
        int j;

        if (p->state == 0)
            continue;
        if (p->fadeCount == 0) {
            if (p->state == 2) {
                fn_0202E728(i);
                continue;
            }
        } else {
            p->fade += p->fadeStep;
            p->fadeCount--;
            if (p->fadeCount == 0)
                p->fade = p->fadeEnd;
        }
        busy = 0;
        for (j = 0; j < 10; j++) {
            SndTrack *t = p->tracks[j];

            if (t != 0) {
                if ((u8)fn_0202DFC8(t) == 0)
                    busy = 1;
                else
                    p->tracks[j] = 0;
            }
        }
        if (!busy)
            fn_0202E728(i);
    }
}

/* start song `idx` on player `player` */
void fn_0202E5E0(u32 player, u32 idx)
{
    const SoundData *sd = gSoundData_03000294;
    const u8 *song = sd->songs + RD32(sd->songs + idx * 4);
    const u8 *prg = sd->songPrg + RD32(sd->songPrg + idx * 4);

    fn_0202E634(player, song, (const u16 *)prg);
}

/* start single-track sound `track` of sfx bank entry `idx` on player `player` */
void fn_0202E608(u32 player, u32 idx, u32 track)
{
    const SoundData *sd = gSoundData_03000294;
    const u8 *song = sd->sfx + RD32(sd->sfx + idx * 4);
    const u8 *prg = sd->sfxPrg + RD32(sd->sfxPrg + idx * 4);

    fn_0202E6BC(player, song, (const u16 *)prg, track);
}

/* song: byte 0 = number of tracks, then u16 offsets of their byte code (0 = unused) */
void fn_0202E634(u32 idx, const u8 *song, const u16 *prg)
{
    SndPlayer *p = &gPlayers_03000C64[idx];
    const u16 *offs;
    s8 n;
    int i;

    if (p->state != 0)
        fn_0202E728(idx);
    p->song = song;
    p->prgTbl = prg;
    p->mode = 0;
    fn_0202E510(p);
    n = (s8)song[0];
    offs = (const u16 *)(song + 2);
    for (i = 0; i < n; i++, offs++) {
        if (*offs != 0) {
            p->tracks[i] = fn_0202DE9C();
            fn_0202DEC4(p->tracks[i], p, p->song + *offs);
        }
    }
    p->state = 1;
}

/* sfx: like fn_0202E634 but one track; `track` indexes the u16 offset table at the start of
 * the data */
void fn_0202E6BC(u32 idx, const u8 *song, const u16 *prg, u32 track)
{
    SndPlayer *p = &gPlayers_03000C64[idx];

    if (p->state != 0)
        fn_0202E728(idx);
    p->song = song;
    p->prgTbl = prg;
    p->mode = 1;
    fn_0202E510(p);
    p->tracks[0] = fn_0202DE9C();
    fn_0202DEC4(p->tracks[0], p, p->song + RD16(p->song + track * 2));
    p->state = 1;
}

void fn_0202E728(u32 idx)
{
    SndPlayer *p = &gPlayers_03000C64[idx];
    int i;

    if (p->state != 0) {
        for (i = 0; i < 10; i++) {
            fn_0202DFB0(p->tracks[i]);
            p->tracks[i] = 0;
        }
        p->state = 0;
    }
}

/* fade player `idx` out over `frames` and stop it */
void fn_0202E764(u32 idx, u32 frames)
{
    SndPlayer *p = &gPlayers_03000C64[idx];

    if (p->state != 0) {
        p->state = 2;
        p->fadeEnd = 0;
        p->fadeCount = frames;
        p->fadeStep = sdiv(-(int)p->fade, frames);
    }
}

void fn_0202E79C(u32 idx, u8 paused)
{
    SndPlayer *p = &gPlayers_03000C64[idx];

    p->flags = (p->flags & ~PLAYER_FLAG_PAUSED) | (paused & 1);
}

u32 fn_0202E7C0(u32 idx)
{
    return gPlayers_03000C64[idx].state;
}

/* ---------------------------------------------------------------- command queue */

void fn_0202E7D4(void)
{
    gQWrite_03000288++;
    if (gQWrite_03000288 == gQEnd_03000290)
        gQWrite_03000288 = gQueue_03000050;
}

void fn_0202E7FC(void)
{
    gQRead_03000284 = gQueue_03000050;
    gQWrite_03000288 = gQueue_03000050;
    gQCommit_0300028C = gQueue_03000050;
    gQEnd_03000290 = gQueue_03000050 + 46;
    gNoteHook_03000048 = 0;
    gCmdHook_0300004C = 0;
}

/* next command to run, or 0 when everything committed so far was handled */
SndCmd *fn_0202E83C(void)
{
    SndCmd *c = gQRead_03000284;

    if (c == gQCommit_0300028C)
        return 0;
    gQRead_03000284 = c + 1;
    if (gQRead_03000284 == gQEnd_03000290)
        gQRead_03000284 = gQueue_03000050;
    return c;
}

/* everything queued so far becomes visible to the handler */
void fn_0202E878(void)
{
    gQCommit_0300028C = gQWrite_03000288;
}

/* queue setters: command 0 = start song `song` on player `player` */
void fn_0202E88C(u16 player, u16 song)
{
    SndCmd *c = gQWrite_03000288;

    c->cmd = 0;
    c->a = player;
    c->b = song;
    fn_0202E7D4();
}

/* 1 = start single-track sfx (a = player << 16 | bank entry, b = track) */
void fn_0202E8B0(u32 player, u16 idx, u16 track)
{
    SndCmd *c = gQWrite_03000288;

    c->cmd = 1;
    c->a = (player << 16) | idx;
    c->b = track;
    fn_0202E7D4();
}

/* 2 = fade out a player (a) over b frames */
void fn_0202E8D8(u16 player, u16 frames)
{
    SndCmd *c = gQWrite_03000288;

    c->cmd = 2;
    c->a = player;
    c->b = frames;
    fn_0202E7D4();
}

/* FIXME(dead, unverified) 3 = pause/resume player a */
void fn_0202E8FC(u16 player, u8 paused)
{
    SndCmd *c = gQWrite_03000288;

    c->cmd = 3;
    c->a = player;
    c->b = paused;
    fn_0202E7D4();
}

/* FIXME(dead, unverified) 0x200 = fade out all players in mask `mask` over `frames` */
void fn_0202E920(u32 mask, u16 frames)
{
    SndCmd *c = gQWrite_03000288;

    c->cmd = 0x200;
    c->a = frames;
    c->b = mask;
    fn_0202E7D4();
}

/* FIXME(dead, unverified) 0x201 = pause/resume all players in mask */
void fn_0202E940(u32 mask, u8 paused)
{
    SndCmd *c = gQWrite_03000288;

    c->cmd = 0x201;
    c->a = paused;
    c->b = mask;
    fn_0202E7D4();
}

/* FIXME(dead, unverified) 4 = set tempo adjustment of player a */
void fn_0202E964(u16 player, s16 adj)
{
    SndCmd *c = gQWrite_03000288;

    c->cmd = 4;
    c->a = player;
    c->b = adj;
    fn_0202E7D4();
}

/* FIXME(dead, unverified) 5 = set the volume byte at player+0x41 */
void fn_0202E988(u16 player, u8 v)
{
    SndCmd *c = gQWrite_03000288;

    c->cmd = 5;
    c->a = player;
    c->b = v;
    fn_0202E7D4();
}

/* FIXME(dead, unverified) 6 = set the byte at player+0x44 (note hook flag) */
void fn_0202E9AC(u16 player, u8 v)
{
    SndCmd *c = gQWrite_03000288;

    c->cmd = 6;
    c->a = player;
    c->b = v;
    fn_0202E7D4();
}

/* FIXME(dead, unverified) 0x100 = mute (a & 0xFF) the tracks of player (a >> 16) in mask */
void fn_0202E9D0(u32 player, u32 mask, u8 v)
{
    SndCmd *c = gQWrite_03000288;

    c->cmd = 0x100;
    c->a = (player << 16) | v;
    c->b = mask;
    fn_0202E7D4();
}

/* 0x102 = set expression (track byte +0x4E) of the tracks in mask */
void fn_0202E9F8(u32 player, u32 mask, u8 v)
{
    SndCmd *c = gQWrite_03000288;

    c->cmd = 0x102;
    c->a = (player << 16) | v;
    c->b = mask;
    fn_0202E7D4();
}

/* FIXME(dead, unverified) 0x103 = pitch bend (low byte) and range (next byte) */
void fn_0202EA20(u32 player, u32 mask, u8 range, u8 bend)
{
    SndCmd *c = gQWrite_03000288;

    c->cmd = 0x103;
    c->a = (player << 16) | (range << 8) | bend;
    c->b = mask;
    fn_0202E7D4();
}

/* FIXME(dead, unverified) 0x101 = pan of the tracks in mask */
void fn_0202EA50(u32 player, u32 mask, u8 v)
{
    SndCmd *c = gQWrite_03000288;

    c->cmd = 0x101;
    c->a = (player << 16) | v;
    c->b = mask;
    fn_0202E7D4();
}

/* FIXME(dead, unverified) 0x300 (no handler) */
void fn_0202EA78(u8 v)
{
    SndCmd *c = gQWrite_03000288;

    c->cmd = 0x300;
    c->a = v;
    fn_0202E7D4();
}

/* FIXME(dead, unverified) 0x304 (no handler) */
void fn_0202EA98(u8 v)
{
    SndCmd *c = gQWrite_03000288;

    c->cmd = 0x304;
    c->a = v;
    fn_0202E7D4();
}

/* FIXME(dead, unverified) 0x301 = call function a with argument b from the queue */
void fn_0202EAB8(u32 fn, u32 arg)
{
    SndCmd *c = gQWrite_03000288;

    c->cmd = 0x301;
    c->a = fn;
    c->b = arg;
    fn_0202E7D4();
}

/* FIXME(dead, unverified) 0x302 = set the command hook (0x0300004C) */
void fn_0202EAD8(u32 fn)
{
    SndCmd *c = gQWrite_03000288;

    c->cmd = 0x302;
    c->a = fn;
    fn_0202E7D4();
}

/* FIXME(dead, unverified) 0x303 = set the note hook (0x03000048) */
void fn_0202EAF4(u32 fn)
{
    SndCmd *c = gQWrite_03000288;

    c->cmd = 0x303;
    c->a = fn;
    fn_0202E7D4();
}

/* ---------------------------------------------------------------- command handlers
 * (table at 0x02030140, indexed by command >> 8) */

/* commands 0-6: per-player */
void fn_0202EB10(SndCmd *c)
{
    SndPlayer *p = &gPlayers_03000C64[c->a];

    switch (c->cmd) {
    case 0:
        fn_0202E5E0(c->a, c->b);
        break;
    case 1:
        fn_0202E608(c->a >> 16, c->a & 0xFFFF, c->b);
        break;
    case 2:
        fn_0202E764(c->a, c->b);
        break;
    case 3:
        fn_0202E79C(c->a, c->b);
        break;
    case 4:
        p->tempoAdj = c->b;
        break;
    case 5:
        p->vol41 = c->b;
        break;
    case 6:
        p->hookFlag = c->b;
        break;
    }
}

/* commands 0x100-0x103: per-track settings of the player in a >> 16, tracks chosen by the
 * bit mask b (consumed as it goes) */
void fn_0202EBA4(SndCmd *c)
{
    u32 a = c->a;
    SndPlayer *p = &gPlayers_03000C64[a >> 16];
    SndTrack **slot = p->tracks;
    u32 n = 0;
    u32 m = c->b;

    if (c->cmd < 0x100 || c->cmd > 0x103 || m == 0)
        return;
    for (;;) {
        SndTrack *t = *slot;

        if ((m & 1) && t != 0) {
            switch (c->cmd) {
            case 0x100: t->mute = a; break;
            case 0x101: t->pan = a; break;
            case 0x102: t->expr = a; break;
            case 0x103:
                t->bendRange = (a & 0xFF00) >> 8;
                t->bend = (u8)a;
                break;
            }
        }
        slot++;
        n++;
        m = c->b >> 1;
        c->b = m;
        if (m == 0 || n > 9)
            break;
    }
}

/* commands 0x200/0x201: all players in mask b: fade out / pause */
void fn_0202ECC0(SndCmd *c)
{
    u32 n = 0;
    u32 m;

    if (c->cmd != 0x200 && c->cmd != 0x201)
        return;
    m = c->b;
    if (m == 0)
        return;
    for (;;) {
        if (m & 1) {
            if (c->cmd == 0x200)
                fn_0202E764(n, c->a);
            else
                fn_0202E79C(n, (u8)c->a);
        }
        n++;
        m = c->b >> 1;
        c->b = m;
        if (m == 0 || n > 0x13)
            break;
    }
}

/* commands 0x300-0x303: call a function / set the hooks */
void fn_0202ED30(SndCmd *c)
{
    switch (c->cmd) {
    case 0x301:
        ((void (*)(u32))c->a)(c->b);
        break;
    case 0x302:
        gCmdHook_0300004C = (void (*)(SndTrack *, u32))c->a;
        break;
    case 0x303:
        gNoteHook_03000048 = (void (*)(SndTrack *, u32, u32, u32))c->a;
        break;
    }
}

/* drain the queue */
void fn_0202ED7C(void)
{
    SndCmd *c;

    while ((c = fn_0202E83C()) != 0)
        gCmdHandlers_02030140[c->cmd >> 8](c);
}
