/* gfx1: received files into palettes / VRAM, and the display-register shadows (DISPCNT,
 * blending, windows, the per-line BG wave) that the V-blank handler (fn_02027AA4) writes. */
#include "gfx1.h"

void fn_0202B718(void);
void fn_0202CCC4(u32 received);
void fn_0202CED4(u32 arg);
void fn_0202CF24(u32 arg);
void fn_0202D07C(u32 id, u32 arg);

/* BG palette buffer A -> B */
void fn_02026D70(void)
{
    CpuFastSet(gBgPalA_03004D10, gBgPalB_03001540, 0x80);
}

/* OBJ palette buffer A -> B */
void fn_02026D88(void)
{
    CpuFastSet(gObjPalA_030044B0, gObjPalB_03001220, 0x80);
}

/* A file has arrived completely: finish what its destination needs. */
void fn_02026DA0(void)
{
    struct State_030014F0 *s = &gState_030014F0;
    u32 dest = gFileDest_030014B0;

    if (dest == FILE_DEST_NONE) {
        s->filesPending = 0;
    } else if (dest == FILE_DEST_RESET) {
        fn_020273B0();
    } else if (gFileMode_030044A0 == 0) {
        /* raw: the whole file is still in the receive buffer; CpuSet aligns the odd
         * palette tags down, so these land in palette RAM itself */
        CpuSet(gFileBuf_02000200, (void *)dest, (gFileSize_03001214 << 10) >> 11);
        switch (gFileDest_030014B0) {
        case FILE_DEST_BGPAL_A:
            s->field_0x1e = gBgPalA_03004D10[0];
            s->field_0x48_5 = 1;
            break;
        case FILE_DEST_BGPAL_B:
            s->field_0x20 = gBgPalB_03001540[0];
            break;
        case FILE_DEST_OBJPAL_A:
            fn_02026D88();
            break;
        }
    } else {
        /* compressed: fn_02026F3C already wrote the data as it was decompressed */
        switch (dest) {
        case FILE_DEST_OBJPAL_A:
            fn_02026D88();
            break;
        case FILE_DEST_BGPAL_A:
            fn_02026D70();
            s->field_0x1e = gBgPalA_03004D10[0];
            s->field_0x48_5 = 1;
            break;
        case FILE_DEST_BGPAL_B:
            s->field_0x20 = gBgPalB_03001540[0];
            break;
        case FILE_DEST_GRID0:
            if (s->prevLayer != 0)
                s->bgMapsDirty = 0;
            fn_020292D8();
            break;
        case FILE_DEST_GRID1:
            if (s->prevLayer != 0)
                s->bgMapsDirty = 0;
            fn_02029344();
            gGimmickFlags_03001424 = 0;
            gGimmickFlags_03003898 = gGimmickFlags_03001424;
            break;
        default:
            if (gFileDest_030014B0 == FILE_DEST_BGCHARS) {
                fn_0202B718();
                /* characters 16-23: the 4 frames of the animated BG characters 16-17 */
                CpuFastSet((void *)(VRAM + 0x200), gBgAnimChars_02030C80, 0x40);
                s->bgAnimFrame = 0;
                s->bgAnimTimer = 0;
                s->bgAnimOn = 1;
            }
            break;
        }
    }
    gKeyAck_03002F24 = 2;
}

/* A record with file data: append it, and for compressed files run the decompressor on
 * what has arrived and copy its new output to the destination. */
void fn_02026F3C(void)
{
    struct State_030014F0 *s = &gState_030014F0;
    u32 old, new, count;
    const u8 *src;
    u32 dest;

    CpuSet((u8 *)gLink_03005A40.record + 8, gFileWrite_03002F28,
           ((gRecord_030046C0.dataBytes >> 2) & 0x1FFFFF) | CPU_SET_32BIT);
    gFileWrite_03002F28 += (gRecord_030046C0.dataBytes >> 2) << 2;
    gFileSize_03001214 += gRecord_030046C0.dataBytes;

    if (gFileMode_030044A0 == 0)
        return;
    if (gFileMode_030044A0 == 1) {
        gFileMode_030044A0++;
        gYazOutSize_03005C54 = gFileBuf_02000200[4] << 24 | gFileBuf_02000200[5] << 16
                          | gFileBuf_02000200[6] << 8 | gFileBuf_02000200[7];
        gYazOut_03005C3C = 0;
        gYazSrc_03005C4C = gFileBuf_02000200;
        gYazDst_03005C44 = (u8 *)gYazOutBuf_02007000;
        gYazIn_03005C48 = 0x10;
        gYazCode_03005C50 = gFileBuf_02000200[0x10];
        gYazMask_03005C40 = 0;
    }

    old = gYazOut_03005C3C;
    fn_0202CCC4(gFileSize_03001214);
    new = gYazOut_03005C3C;
    if (new == old)
        return;
    old &= ~1;
    src = gYazDst_03005C44 + old;
    count = ((s32)(new - old) / 2) & 0x1FFFFF;
    dest = gFileDest_030014B0;
    if (dest == FILE_DEST_BGPAL_A) {
        CpuSet(src, (u8 *)gBgPalA_03004D10 + old, count);
    } else if (dest == FILE_DEST_BGPAL_B) {
        if (s->filesPending)
            CpuSet(src, (u8 *)gBgPalB_03001540 + old, count);
    } else if (dest == FILE_DEST_OBJPAL_A) {
        CpuSet(src, (u8 *)gObjPalA_030044B0 + old, count);
    } else if (dest == FILE_DEST_OBJPAL_B) {
        CpuSet(src, (u8 *)gObjPalB_03001220 + old, count);
    } else if (dest != FILE_DEST_GRID0 && dest != FILE_DEST_GRID1) {
        /* the grids are expanded into BG maps when complete (fn_02026DA0) */
        CpuSet(src, (u8 *)dest + old, count);
    }
}

/* V-blank: play the sound requested this frame */
void fn_020270F0(void)
{
    struct State_030014F0 *s = &gState_030014F0;
    u8 req = s->soundRequest;

    if (req == 0x11)
        fn_0202CED4(0);
    else if (req == 0x12)
        fn_0202CF24(0x3C);
    else if (req != 0 && req <= 0x10)
        fn_0202D07C(gSoundIds_0202FCD0[req], 0);
    s->soundRequest = 0;
}

/* request a sound; the highest request of a frame wins */
void fn_02027150(u8 id)
{
    struct State_030014F0 *s = &gState_030014F0;

    if (id <= 15) {
        u8 req = gSoundPrio_0202FCE3[id];
        if (req > s->soundRequest)
            s->soundRequest = req;
    }
}

/* the blend settings of this frame; returns dispcnt, possibly without BG2 */
u16 fn_02027178(u16 dispcnt)
{
    struct State_030014F0 *s = &gState_030014F0;

    if (s->field_0x47_0 != 0) {
        if (s->field_0x47_2 != 0 || s->bldy > 10)
            dispcnt &= ~DISPCNT_BG2;
        s->bldcnt = 0xEC;               /* darken BG2, BG3, OBJ, backdrop */
        if (s->bldy <= 15)
            s->bldy++;
    } else if (gMsgEnable_03002560) {
        if (s->field_0x47_2 != 0)
            dispcnt &= ~DISPCNT_BG2;
        s->bldcnt = 0xEC;
        s->bldy = 4;
    } else if (s->field_0x47_2 == 1) {
        s->bldcnt = 0x3844;             /* alpha: BG2 over BG3, OBJ, backdrop */
        s->bldEva = 8;
        s->bldEvb = 15;
        s->bldy = 0;
    } else if (s->field_0x47_2 == 2) {
        s->bldcnt = 0x3844;
        s->bldEva = 0;
        s->bldEvb = 14;
        s->bldy = 0;
    } else if (s->bldy != 0) {
        s->bldy--;
    } else {
        s->bldcnt = 0x2C40;             /* alpha: OBJ (semi-transparent) over BG2, BG3, backdrop */
        s->bldEva = 9;
        s->bldEvb = 7;
    }
    return dispcnt;
}

/* the main loop's DISPCNT for this frame */
void fn_0202724C(void)
{
    struct State_030014F0 *s = &gState_030014F0;
    u16 d = s->dispcnt;

    if (s->filesPending)
        return;
    if (s->effectState != 0)
        fn_02027A78(1);
    if (gUnk_030046B0 == 0 || !s->field_0x48_2)
        d &= ~(DISPCNT_BG2 | DISPCNT_BG3);
    else
        d |= DISPCNT_BG2 | DISPCNT_BG3 | DISPCNT_OBJ;
    if (s->field_0x47_0 == 3)
        d &= ~DISPCNT_OBJ;
    if (s->field_0x48_2)
        d |= DISPCNT_BG0;
    else
        d &= ~DISPCNT_BG0;

    if (gUnk_03005820) {
        d |= DISPCNT_OBJ;
        d &= ~DISPCNT_BG1;
        if (!gMsgEnable_03002560) {
            s->bg1hofs = 0;
            d |= DISPCNT_BG1;
        }
    } else if (s->field_0x48_1 || s->field_0x47_0 == 3 || !s->field_0x48_2) {
        s->bg1hofs = 0;
        d |= DISPCNT_BG1;
    } else if (!s->field_0x48_6) {
        s->bg1hofs = 0x100;
        d |= DISPCNT_BG1;
    } else {
        d &= ~DISPCNT_BG1;
    }

    if (s->effectState == 0 || (u8)(s->field_0x3c - 2) > 1)
        d = fn_02027178(d) & ~DISPCNT_WIN0;
    s->dispcnt = d;
    if (s->waveOn)
        fn_02027530();
}

/* FILE_DEST_RESET: back to the start state */
void fn_020273B0(void)
{
    struct State_030014F0 *s = &gState_030014F0;

    s->dispcnt = DISPCNT_OBJ | DISPCNT_BG1;
    s->bldcnt = 0;
    s->bldEva = 16;
    s->bldEvb = 16;
    s->bldy = 0;
    s->filesPending = 1;
    gUnk_030046B0 = 0;
    s->prevLayer = 0xFF;
    s->layer = 0xFF;
    s->field_0x48_5 = 0;
    s->field_0x48_2 = 0;
    s->field_0x48_1 = 1;
    s->field_0x47_0 = 0;
    s->field_0x34 = 0xF;
    s->life = 0;
    s->field_0x36 = 0;
    s->maxLife = 0;
    s->field_0x22 = 0;
    s->field_0x49_4 = 0;
    s->field_0x49_5 = 0;
    s->msgOpen = 0;
    s->bgMapsDirty = 0;
    s->effectState = 0;
    s->waveMode = 0;
    s->keyBit15 = 0;
    fn_02028078();
}

/* one table of 160 line scroll values: base + amp * sin(phase + 2 * line) */
void fn_02027484(u16 *lines, u8 phase, u16 amp)
{
    struct State_030014F0 *s = &gState_030014F0;
    u16 base = s->bufSel ? s->bgScroll[0].x : s->bgScroll[1].x;
    int i;

    for (i = 0; i < 160; i++) {
        *lines++ = base + ((gSine_0202FE44[phase] * amp) >> 8);
        phase += 2;
    }
}

/* start the line wave */
void fn_020274D8(void)
{
    struct State_030014F0 *s = &gState_030014F0;

    if (s->waveMode == 4)
        s->waveAmp = 0x60;
    else if (s->waveMode == 5)
        s->waveAmp = 3;
    else
        s->waveAmp = 8;
    s->wavePhase = 0;
    fn_02027484(gWaveLinesA_02030D80, 0, s->waveAmp);
    s->waveBuf = 0;
    s->waveOn = 1;
}

/* advance the line wave by a frame, into the table not on screen */
void fn_02027530(void)
{
    struct State_030014F0 *s = &gState_030014F0;
    u16 *lines;
    u16 y;

    if (s->waveMode == 4 || s->waveMode == 0)
        s->waveAmp--;
    if (s->waveAmp == 0) {
        s->waveOn = 0;
        return;
    }
    lines = s->waveBuf ? gWaveLinesA_02030D80 : gWaveLinesB_02030EC0;
    switch (s->waveMode) {
    case 2:
        y = s->bufSel ? s->bgScroll[0].y : s->bgScroll[1].y;
        s->wavePhase += 0xC0 + (0x160 - y) * 7;
        break;
    case 3:
        y = s->bufSel ? s->bgScroll[0].y : s->bgScroll[1].y;
        s->wavePhase += 0xC0 + y * 7;
        break;
    case 5:
        s->wavePhase += 0x120;
        break;
    default:
        s->wavePhase += s->waveAmp * 16 + 0x100;
        break;
    }
    fn_02027484(lines, s->wavePhase >> 8, s->waveAmp);
    s->waveBuf ^= 1;
}

/* start screen effect `kind` (run by gEffectHandlers_0202FCF4[kind - 1]) */
void fn_02027624(u8 kind)
{
    struct State_030014F0 *s = &gState_030014F0;

    if (kind == 2) {
        s->bldcnt = 0xFC;               /* darken everything but the backdrop */
        s->bldy = 0;
    } else if (kind == 3) {
        s->bldcnt = 0xFC;
        s->bldy = 8;
        REG_WININ = 0x1F;
        REG_WINOUT = 0x3F;
        REG_WIN0H = 0xF0;
        REG_WIN0V = 0xA0;
        s->dispcnt |= DISPCNT_WIN0;
    }
    s->field_0x3d = 0;
    s->field_0x3c = kind;
    s->effectState = 1;
}

void fn_02027A78(u8 kind)
{
    if (kind == gState_030014F0.field_0x3c)
        gEffectHandlers_0202FCF4[kind - 1]();
}
