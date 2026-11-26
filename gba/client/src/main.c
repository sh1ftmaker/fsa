/* The core of the client program: init, the main loop, the record parser and the V-blank
 * handler.
 *
 * Not here, on purpose: crt0_start (0x020258C0, the AGB SDK's crt0: IRQ / system stacks,
 * the IRQ vector, `bx` to AgbMain) and intr_main (0x020258FC, the SDK's priority-ordered
 * ARM IRQ dispatcher, which fn_020265A4 copies to IWRAM). Both are SDK code that the build
 * leaves untouched in the image. */
#include "client.h"

#define LINK gLink_03005A40

/* other subsystems (gfx1.c, gfx2.c, sound.c) */
void fn_02026DA0(void);
void fn_02026F3C(void);
void fn_020270F0(void);
u16 fn_02027178(u16 dispcnt);
void fn_0202724C(void);
void fn_020274D8(void);
void fn_02027624(u8 kind);
void fn_02027A78(u8 kind);
void fn_02027DE0(void);
void fn_02028078(void);
void fn_020280C8(void);
void fn_02028140(void);
void fn_02028F40(void);
void fn_02029220(void);
void fn_02029278(void);
void fn_0202A204(void);
void fn_0202B1CC(void);
void fn_0202B4AC(void);
void fn_0202C614(void);
void fn_0202C780(void);
void fn_0202CE04(void);
void fn_0202CE1C(void);
void fn_0202D24C(void);
void fn_0202D250(void);

/* gfx1's buffers (see gfx1.h) */
struct ObjTileCopy { const u8 *src; u8 *dst; };
extern struct ObjTileCopy gObjTileCopies_03005720[16][2];
extern u16 gOamBufA_03001F60[512];
extern u16 gOamBufB_030038A0[512];
extern u16 gBgPalA_03004D10[256];
extern u16 gBgPalB_03001540[256];
extern u16 gObjPalA_030044B0[256];
extern u16 gObjPalB_03001220[256];
extern u16 gEffectBgPal_03004700[256];     /* screen effect 4's palettes FIXME: who fills them */
extern u16 gEffectObjPal_03002360[256];
#define gBgAnimChars_02030C80 ((const u8 *)0x02030C80)
#define gWaveLines_02030D80   ((const u16 *)0x02030D80)
#define gBgMap_02031000       ((const u16 *)0x02031000)
#define gBgMap_0203E000       ((const u16 *)0x0203E000)

/* the program's own data */
extern const u8 gLzChars_0202F3FC[];       /* LZ77: BG characters at 0x06006000 */
extern const u8 gLzMap_0202FB3C[];         /* LZ77: a BG map at 0x0600A000 */
extern const u16 gPalette_0202F93C[256];   /* the BG palette at boot */

#define INTR_VECTOR (*(void *volatile *)0x03007FFC)

/* ---- the record parser ---- */

/* Check the record the main loop works on and take its header, word 1 and, by kind, the
 * view (marks, scroll, sprite words, mask word) or message characters. Returns 0 when the
 * checksum does not match (Record_030046C0.valid = 0). */
int fn_02025F78(void)
{
    RecordWord *rec = LINK.record;
    struct Record_030046C0 *r = &gRecord_030046C0;
    struct State_030014F0 *s = &gState_030014F0;
    const u8 *p;
    u8 sum;
    u32 i, n, base;

    r->sizeSel = rec[0].head.sizeSel;
    r->words = gRecordWords_0202F3F0[r->sizeSel];
    r->dataBytes = (r->words - 2) * 4;
    sum = 0;
    p = rec[2].bytes;
    for (i = 0; i < r->dataBytes; i++)
        sum += *p++;
    if (sum != rec[0].head.checksum) {
        r->valid = 0;
        return 0;
    }
    r->valid = 1;

    /* word 0 */
    r->kind = rec[0].head.kind;
    r->phase = rec[0].head.phase;
    r->selfPlayer = rec[0].head.player;
    s->layer = rec[0].head.valid;
    s->field_0x48_1 = rec[0].head.field_0x2_5;
    s->setMask = rec[0].head.setMask;
    r->effect = rec[0].head.effect;
    for (i = 0; i < 4; i++)
        s->linkBits[i] = (rec[0].head.links >> i) & 1;

    /* word 1: its layout depends on the phase */
    rec = LINK.record + 1;
    if ((int)rec->even.sound > s->soundRequest)
        s->soundRequest = rec->even.sound;
    if (!(r->phase & 1)) {
        s->maxLife = (rec->even.maxLife + 1) * 4;
        s->life = rec->even.life;
        s->choice = rec->even.choice;
        s->field_0x22 = rec->even.counter - 5000;
        if (r->phase == 0)
            gUnk_03005820 = rec->even.flag15;
        else
            s->field_0x48_7 = rec->even.flag15;
    } else {
        u32 t = rec->odd.timerHi << 1 | rec->odd.timerLo;

        if (t > 20) {
            s->field_0x24 = t - 20;
            s->field_0x48_6 = 0;
        } else {
            s->field_0x24 = t;
            s->field_0x48_6 = 1;
        }
        r->field_0x30 = rec->odd.blend << 4 | rec->odd.squash;
        r->states = rec->odd.states;
        if (r->phase == 1) {
            s->field_0x47_0 = rec->phase1.flags;
            s->field_0x34 = rec->phase1.item;
        } else {
            s->field_0x48_2 = rec->odd.bit15;
            s->field_0x49_4 = rec->odd.bit14;
            r->offsetMode = rec->odd.offsetMode;
            r->field_0x33 = rec->odd.bits5;
        }
    }

    rec = LINK.record;
    switch (r->kind) {
    case REC_IDLE:
        gMsgEnable_03002560 = rec[3].mark.scrollBit;
        r->overlay = rec[5].mark.scrollBit;
        break;

    case REC_VIEW: {
        const RecordMark *m = &rec[2].mark;
        SpriteWord *sp;

        /* the 9-bit scroll is spread over the marks' spare bits */
        r->scrollX = m[0].scroll << 5 | m[0].scrollBit << 4 | m[1].scroll;
        r->scrollY = m[2].scroll << 5 | m[2].scrollBit << 4 | m[3].scroll;
        gMsgEnable_03002560 = m[1].scrollBit;
        r->overlay = m[3].scrollBit;
        s->field_0x08 = m[r->selfPlayer].x;
        s->field_0x0a = m[r->selfPlayer].y;
        for (i = 0; i < 4; i++) {
            PlayerWord *pw = &r->players[i];

            pw->x = m[i].x;
            pw->y = m[i].y;
            pw->frame = m[i].idHi << 8 | m[i].idLo;
            pw->squash = ((r->field_0x30 & 0xF) >> i) & 1;
            pw->player = i;
            pw->layer = (r->states >> (i * 2)) & 3;
            pw->blend = ((r->field_0x30 >> 4) >> i) & 1;
        }

        /* the sprite words fill one half of the table, by the phase */
        base = (r->phase & 1) ? SPRITES_PER_HALF : 0;
        n = r->words - 7;
        sp = &gSprites_030058A0[base];
        for (i = 0; i < n; i++, sp++) {
            const RecordSprite *w = &rec[6 + i].sprite;

            sp->x = w->x;
            sp->y = w->y;
            sp->frame = w->idHi << 8 | w->idLo;
            sp->kind = w->kind;
            sp->scale2x = w->scale2x;
            sp->modeLo = w->spin;
            sp->modeHi = 0;
        }
        for (; i < SPRITES_PER_HALF; i++)
            gSprites_030058A0[base + i].x = SPRITE_X_UNUSED;

        /* the layer mask word: the low half of a 64-bit mask in even phases */
        if (!(r->phase & 1))
            gGimmickFlags_03003898 = rec[r->words - 1].raw;
        else
            gGimmickFlags_03001424 = rec[r->words - 1].raw;
        break;
    }

    case REC_MSG_START:
    case REC_MSG_DATA:
    case REC_MSG_END: {
        const u8 *src = rec[2].bytes;
        u16 *dst;

        /* 0xFFFF first starts the buffer again */
        if (src[0] == 0xFF && src[1] == 0xFF) {
            gMsgLen_03005898 = 0;
            dst = gMsgText_030025A0;
        } else {
            dst = &gMsgText_030025A0[gMsgLen_03005898];
        }
        if ((s8)gMsgLen_03005898 < 0)
            break;
        if (r->dataBytes < (u32)(MSG_TEXT_LEN - gMsgLen_03005898) * 2) {
            CpuSet(src, dst, CPU_SET_32BIT | ((r->dataBytes / 4) & 0x1FFFFF));
            gMsgLen_03005898 += r->dataBytes / 2;
        } else {
            CpuSet(src, dst, CPU_SET_16BIT | ((MSG_TEXT_LEN - gMsgLen_03005898) & 0x1FFFFF));
            gMsgLen_03005898 = MSG_TEXT_LEN;
        }
        break;
    }
    }
    return 1;
}

/* ---- init ---- */

/* Clear BG VRAM from 0x0600A000 and the HUD map buffer. */
void fn_020264C0(void)
{
    vu16 *p;
    volatile u32 zero;

    for (p = (vu16 *)(VRAM + 0xA000); p <= (vu16 *)(VRAM + 0xFFFF); p++)
        *p = 0;
    zero = 0;
    CpuFastSet((const void *)&zero, gHudMap_03003CA0, CPU_SET_FILL | 0x200);
}

/* The program's own BG: characters and a map from the image, the boot palette, the map's
 * palette set to 6 + the port (the player's colour). */
void fn_020264F8(void)
{
    vu16 *p;
    int i;

    LZ77UnCompVram(gLzChars_0202F3FC, (void *)(VRAM + 0x6000));
    LZ77UnCompVram(gLzMap_0202FB3C, (void *)(VRAM + 0xA000));
    REG_DMA3SAD = (u32)gPalette_0202F93C;
    REG_DMA3DAD = BG_PLTT;
    REG_DMA3CNT = DMA_ENABLE | DMA_32BIT | 0x80;
    (void)REG_DMA3CNT;
    CpuFastSet(gPalette_0202F93C, gBgPalB_03001540, 0x80);
    gState_030014F0.field_0x20 = gState_030014F0.field_0x1e = gPalette_0202F93C[0];
    p = (vu16 *)(VRAM + 0xA2C0);
    for (i = 0x5F; i >= 0; i--, p++)
        *p = (*p & 0x0FFF) | (gPort_03001210 + 6) << 12;
    REG_BG0CNT = 0x1201;
    REG_BG0HOFS = 0;
    REG_BG0VOFS = 0;
}

void fn_020265A4(void)
{
    struct State_030014F0 *s = &gState_030014F0;
    volatile u32 zero0, zero1, zero2;
    int i;

    RegisterRamReset(0xC0);
    REG_WAITCNT = 0x4014;
    zero0 = 0;
    CpuSet((const void *)&zero0, (void *)IWRAM, CPU_SET_32BIT | CPU_SET_FILL | 0x1F00);
    zero1 = 0;
    CpuSet((const void *)&zero1, (void *)0x02033000, CPU_SET_32BIT | CPU_SET_FILL | 0x400);

    /* the IRQ table and the dispatcher run from IWRAM */
    REG_DMA3SAD = (u32)gIrqTable_0202FD00;
    REG_DMA3DAD = (u32)gIrqTable_030014C0;
    REG_DMA3CNT = DMA_ENABLE | DMA_32BIT | 9;
    (void)REG_DMA3CNT;
    REG_DMA3SAD = (u32)intr_main;
    REG_DMA3DAD = (u32)gIntrMainCopy_03002F30;
    REG_DMA3CNT = DMA_ENABLE | DMA_32BIT | 0x50;
    (void)REG_DMA3CNT;
    INTR_VECTOR = gIntrMainCopy_03002F30;

    gPort_03001210 = BOOT_PORT;
    fn_0202CE04();

    zero2 = 0;
    REG_DMA3SAD = (u32)&zero2;
    REG_DMA3DAD = OBJ_VRAM;
    REG_DMA3CNT = DMA_ENABLE | DMA_32BIT | DMA_SRC_FIX | 0x2000;
    (void)REG_DMA3CNT;
    zero2 = 0;
    REG_DMA3SAD = (u32)&zero2;
    REG_DMA3DAD = VRAM;
    REG_DMA3CNT = DMA_ENABLE | DMA_32BIT | DMA_SRC_FIX | 0x4000;
    (void)REG_DMA3CNT;

    fn_02028078();
    fn_020264C0();
    fn_020264F8();

    REG_BG1CNT = 0xD400;
    s->bg1hofs = 0;
    REG_BG1HOFS = 0;
    REG_BG1VOFS = 0;
    REG_BG2CNT = 0xD842;
    REG_BG2HOFS = 0;
    REG_BG2VOFS = 0;
    REG_BG3CNT = 0xDC43;
    REG_BG3HOFS = 0;
    REG_BG3VOFS = 0;
    s->bldcnt = 0;
    s->bldEva = 0x10;
    s->bldEvb = 0x10;
    s->bldy = 0;
    s->mosaic = 0;
    s->dispcnt = 0x1200;            /* OBJ, BG1 */
    REG_DISPCNT = 0x1200;
    s->filesPending = 1;
    s->bgAnimOn = 0;
    gUnk_03001F50 = 0;
    gUnk_03005710 = 0;
    for (i = 0; i < 10; i++) {
        gUnk_03003870[i] = 0;
        gUnk_03002570[i] = 0;
    }
    gMsgText_030025A0[0] = 0xFFFF;
    for (i = 1; i < MSG_TEXT_LEN; i++)
        gMsgText_030025A0[i] = 0xFFFE;
    gMsgEnable_03002560 = 0;
    gUnk_03005820 = 0;
    s->field_0x47_0 = 0;
    s->layer = 0xFF;
    s->prevLayer = 0xFF;
    s->field_0x48_1 = 1;
    s->field_0x48_2 = 0;
    s->bgMapsDirty = 0;
    s->palDirty = 0;
    s->field_0x48_5 = 0;
    s->field_0x34 = 0xF;
    s->life = 0;
    s->field_0x36 = 0;
    s->maxLife = 0;
    s->field_0x22 = 0;
    s->field_0x49_4 = 0;
    s->field_0x49_5 = 0;
    gGimmickFlags_03003898 = 0;
    gGimmickFlags_03001424 = 0;
    gUnk_030046B0 = 0;
    gKeyAck_03002F24 = ACK_NONE;
    s->field_0x26 = 0x1E;
    s->effectState = 0;
    s->waveMode = 0;
    s->msgOpen = 0;
    s->keyBit15 = 0;

    REG_IE = INTR_VBLANK | INTR_VCOUNT;
    if (CART_FIXED_96 == 0x96 && CART_GAME_CODE == gGameCode_0202FCC8)
        REG_IE |= INTR_GAMEPAK;
    REG_DISPSTAT = 8;               /* V-blank IRQ */
    REG_IME = 1;
    fn_02025E34();
}

/* ---- the main loop ---- */

/* The keys: held and newly pressed. */
void fn_02026D40(void)
{
    u16 keys = REG_KEYINPUT ^ 0x3FF;

    gKeysNew_03002564 = keys & ~gKeys_03001740;
    gKeys_03001740 = keys;
}

/* Its own function so that tools/harness.py can tell when the C build waits (build.py
 * writes its address range; the original's loop is 0x02026D10-0x02026D24). */
static __attribute__((noinline)) void wait_for_record(void)
{
    while (!gRecordReady_03002F20) {
        if (LINK.timedOut == 1)
            fn_02025DB0();
    }
}

void fn_02026890(void)
{
    struct Record_030046C0 *r = &gRecord_030046C0;
    struct State_030014F0 *s = &gState_030014F0;

    for (;;) {
        /* the key word for the next record, with the acknowledgement of the last one */
        fn_02026D40();
        gKeyWord_03004D00 = fn_02025A1C(gKeys_03001740 | s->keyBit15 << 15) << 24
                          | s->keyBit15 << 23 | gKeys_03001740 << 8 | gKeyAck_03002F24;
        gKeyAck_03002F24 = ACK_NONE;

        fn_02025F78();
        if (r->valid) {
            if (s->effectState == 0 && r->effect != 0)
                fn_02027624(r->effect);
            if (s->effectState != 1) {
                if (r->kind == REC_VIEW && r->overlay) {
                    gUnk_030046B0 = 1;
                } else if (r->kind == REC_NONE || !r->overlay) {
                    if (gUnk_030046B0 == 1)
                        fn_02028140();
                    gUnk_030046B0 = 0;
                }
            }
            if (r->kind == REC_NONE) {
                s->field_0x34 = 0xF;
                s->field_0x36 = 0;
                s->field_0x49_5 = 0;
            }
            if (s->field_0x34 == 0xF)
                s->field_0x48_2 = 0;
            if (s->field_0x48_2 && r->kind != REC_NONE) {
                if (!gUnk_03005820)
                    fn_0202B4AC();
            } else {
                fn_02028140();
                fn_020280C8();
            }
            fn_0202B1CC();
            fn_0202C780();
            fn_02027DE0();

            switch (r->kind) {
            case REC_VIEW:
                if (s->effectState == 1 && s->field_0x3c != 3)
                    break;
                s->field_0x47_2 = r->field_0x33 & 3;
                fn_02029220();
                fn_02028F40();
                if (s->layer == 1 || s->field_0x48_7)
                    s->waveMode = 5;
                else
                    s->waveMode = r->offsetMode & 7;
                if (s->waveMode == 4 ? s->prevLayer != s->layer
                                     : s->waveMode != 0 && !s->waveOn) {
                    fn_020274D8();
                } else if (s->prevLayer != s->layer && s->waveMode != 5) {
                    s->waveOn = 0;
                }
                fn_0202A204();
                fn_020280C8();
                s->prevLayer = s->layer;
                break;

            case REC_FILE_HEADER:
                gFileWrite_03002F28 = gFileBuf_02000200;
                gFileSize_03001214 = 0;
                gFileSeq_03005824 = r->phase;
                gFileMode_030044A0 = LINK.record[2].bytes[0];
                gFileDest_030014B0 = LINK.record[3].raw;
                if (gFileDest_030014B0 == FILE_DEST_BGCHARS)
                    s->bgAnimOn = 0;
                break;

            /* file and message records carry the phase as a sequence number: a gap resets
             * the link (the GameCube reconnects and starts again) */
            case REC_FILE_DATA:
                gFileSeq_03005824 = (gFileSeq_03005824 + 1) & 3;
                if (gFileSeq_03005824 != r->phase)
                    fn_02025DB0();
                else
                    fn_02026F3C();
                break;

            case REC_FILE_END:
                gFileSeq_03005824 = (gFileSeq_03005824 + 1) & 3;
                if (gFileSeq_03005824 != r->phase) {
                    fn_02025DB0();
                } else {
                    fn_02026F3C();
                    fn_02026DA0();          /* the file is complete: ACK_FILE */
                }
                gFileSeq_03005824 = 0xFF;
                break;

            case REC_IDLE:
                break;

            case REC_MSG_START:
                gFileSeq_03005824 = r->phase;
                s->msgOpen = 0;
                s->field_0x49_7 = 0;
                s->keyBit15 = 0;
                break;

            case REC_MSG_DATA:
                gFileSeq_03005824 = (gFileSeq_03005824 + 1) & 3;
                if (gFileSeq_03005824 != r->phase || s->msgOpen)
                    fn_02025DB0();
                break;

            case REC_MSG_END:
                /* a repeated end (the GameCube missed the ack) is acknowledged again */
                if (gFileSeq_03005824 == 0xFF
                    || ((gFileSeq_03005824 = (gFileSeq_03005824 + 1) & 3) == r->phase
                        && !s->field_0x49_7)) {
                    gKeyAck_03002F24 = ACK_MSG;
                    s->msgOpen = 1;
                } else {
                    s->msgOpen = 0;
                    fn_02025DB0();
                }
                gFileSeq_03005824 = 0xFF;
                s->keyBit15 = 0;
                break;

            case REC_NONE:
                gMsgEnable_03002560 = 0;
                fn_0202C614();
                break;
            }
            fn_0202724C();
            s->frameDone = 1;
        }

        wait_for_record();
        gRecordReady_03002F20 = 0;
        fn_02025F34();
    }
}

void AgbMain(void)
{
    fn_020265A4();
    fn_02026890();
}

/* ---- interrupts ---- */

/* The screen effects (gEffectHandlers_0202FCF4, run from V-blank by fn_02027A78 while
 * State_030014F0.field_0x3c selects them). effectState 1 runs one in, 2 runs it out
 * (started by a view record once the record's effect is over), 3 holds it. */

/* effect 1: mosaic */
void fn_020276A8(void)
{
    struct State_030014F0 *s = &gState_030014F0;
    u32 m;

    if (s->effectState == 1) {
        if (++s->field_0x3d > 0x1F) {
            s->effectState = 3;
        } else {
            m = s->field_0x3d >> 1;
            s->mosaic = m << 12 | m << 8 | m << 4 | m;
        }
    } else if (s->effectState == 2) {
        m = --s->field_0x3d >> 1;
        s->mosaic = m << 12 | m << 8 | m << 4 | m;
        if (s->field_0x3d == 0)
            s->effectState = 0;
    } else if (gRecord_030046C0.effect == 0 && gRecord_030046C0.kind == REC_VIEW) {
        s->field_0x3d = 0x20;
        s->effectState = 2;
        s->bgMapsDirty = 1;
        s->palDirty = 1;
    }
}

/* effect 2: fade to black (BLDY) */
void fn_02027760(void)
{
    struct State_030014F0 *s = &gState_030014F0;

    if (s->field_0x47_2 != 0)
        s->dispcnt &= ~0x0400;          /* BG2 off */
    if (s->effectState == 1) {
        if (s->bldy <= 0xF)
            s->bldy++;
        if (++s->field_0x3d > 0xF)
            s->effectState = 3;
    } else if (s->effectState == 2) {
        if (s->bldy != 0)
            s->bldy--;
        if (--s->field_0x3d == 0) {
            s->effectState = 0;
            s->bldy = 0;
            s->dispcnt = fn_02027178(s->dispcnt);
        }
    } else if (gRecord_030046C0.effect == 0 && gRecord_030046C0.kind == REC_VIEW) {
        s->field_0x3d = 0x10;
        s->effectState = 2;
        s->bgMapsDirty = 1;
        s->palDirty = 1;
    }
}

/* window 0 shrunk to (n * 12, n * 8) from each side */
static void set_window(u32 n)
{
    REG_WIN0H = (n * 12) << 8 | (0xF0 - n * 12);
    REG_WIN0V = (n * 8) << 8 | (0xA0 - n * 8);
}

/* effect 3: a window closing in, then opening */
void fn_02027830(void)
{
    struct State_030014F0 *s = &gState_030014F0;
    u8 n;

    if (s->field_0x47_2 != 0)
        s->dispcnt &= ~0x0400;
    if (s->effectState == 1) {
        if (s->prevLayer == 0 || s->prevLayer == 0xFF) {
            REG_WININ = 0x3F;
            REG_WINOUT = 3;
            REG_WIN0H = 0x7878;
            REG_WIN0V = 0x5050;
            s->effectState = 3;
            return;
        }
        n = ++s->field_0x3d;
        if (n <= 9) {
            set_window(n);
        } else if (n == 10) {
            REG_WININ = 0x3F;
            REG_WINOUT = 3;
            REG_WIN0H = 0xF0;
            REG_WIN0V = 0xA0;
        } else {
            set_window(n - 10);
            if (n > 19)
                s->effectState = 3;
        }
    } else if (s->effectState == 2) {
        n = --s->field_0x3d;
        if (n > 10) {
            set_window(n - 10);
        } else if (n == 10) {
            REG_WININ = 0x1F;
            REG_WINOUT = 0x3F;
            REG_WIN0H = 0x7878;
            REG_WIN0V = 0x5050;
        } else {
            set_window(n);
            if (n == 0) {
                s->dispcnt &= ~0x2000;  /* window 0 off */
                s->effectState = 0;
                s->bldy = 0;
                s->dispcnt = fn_02027178(s->dispcnt);
            }
        }
    } else if (s->field_0x3d == 0) {
        if (gRecord_030046C0.effect == 0 && gRecord_030046C0.kind == REC_VIEW) {
            if (s->layer == 0) {
                s->dispcnt &= ~0x2000;
                s->effectState = 0;
                s->bldy = 0;
                s->dispcnt = fn_02027178(s->dispcnt);
            } else {
                s->field_0x3d = 0x14;
                s->effectState = 2;
            }
        }
        s->bgMapsDirty = 1;
        s->palDirty = 1;
    } else {
        s->field_0x3d--;
    }
}

/* The V-blank handler (gIrqTable_0202FD00[1]): hands the frame the main loop finished to
 * the hardware (OAM, OBJ characters, BG maps, palettes), the display registers, the line
 * wave DMA, the animated BG characters, then sound. */
void fn_02027AA4(void)
{
    struct State_030014F0 *s = &gState_030014F0;
    const u16 *objPal;
    const u8 *src;
    int i;

    fn_0202D24C();
    REG_DMA0CNT = 0;
    REG_DMA3CNT = 0;
    fn_02025F0C();
    if (s->frameDone) {
        if (!s->bufSel) {
            CpuFastSet(gOamBufA_03001F60, (void *)OAM, 0x100);
            for (i = 0; i < s->tileSlotCount[0]; i++) {
                struct ObjTileCopy *c = &gObjTileCopies_03005720[i][0];
                CpuFastSet(c->src, c->dst, 0x10);
                CpuFastSet(c->src + 0x400, c->dst + 0x400, 0x10);
            }
        } else {
            CpuFastSet(gOamBufB_030038A0, (void *)OAM, 0x100);
            for (i = 0; i < s->tileSlotCount[1]; i++) {
                struct ObjTileCopy *c = &gObjTileCopies_03005720[i][1];
                CpuFastSet(c->src, c->dst, 0x10);
                CpuFastSet(c->src + 0x400, c->dst + 0x400, 0x10);
            }
        }
        if (!s->filesPending) {
            if (s->effectState != 1) {
                if (s->bgMapsDirty) {
                    CpuFastSet(gBgMap_02031000, (void *)(VRAM + 0xC000), 0x800);
                    CpuFastSet(gBgMap_0203E000, (void *)(VRAM + 0xE000), 0x800);
                }
                fn_02029278();
            }
            if (s->palDirty) {
                if (s->effectState != 0 && s->field_0x3c == 4) {
                    CpuFastSet(gEffectBgPal_03004700, (void *)BG_PLTT, 0x80);
                    objPal = gEffectObjPal_03002360;
                } else if (s->layer == 1 || !s->field_0x48_5 || s->field_0x48_7) {
                    CpuFastSet(gBgPalB_03001540, (void *)BG_PLTT, 0x80);
                    objPal = gObjPalB_03001220;
                } else {
                    CpuFastSet(gBgPalA_03004D10, (void *)BG_PLTT, 0x80);
                    objPal = gObjPalA_030044B0;
                }
                CpuFastSet(objPal, (void *)OBJ_PLTT, 0x80);
                s->palDirty = 0;
            }
        }
        s->frameDone = 0;
    }

    if (s->effectState != 0) {
        fn_02027A78(2);
        fn_02027A78(3);
    }
    CpuFastSet(gHudMap_03003CA0, (void *)(VRAM + 0x9000), 0x200);
    REG_BG1HOFS = s->bg1hofs;
    REG_DISPCNT = s->dispcnt;
    REG_MOSAIC = s->mosaic;
    REG_BLDCNT = s->bldcnt;
    REG_BLDALPHA = s->bldEvb << 8 | s->bldEva;
    REG_BLDY = s->bldy;
    if (s->waveOn) {
        /* per-line BG2 / BG3 x scroll from the wave table, by H-blank DMA */
        REG_DMA0SAD = (u32)(gWaveLines_02030D80 + 1 + s->waveBuf * 160);
        REG_DMA0DAD = REG_ADDR(0x01C);
        REG_DMA0CNT = 0xA2600001;
        (void)REG_DMA0CNT;
        REG_DMA3SAD = (u32)(gWaveLines_02030D80 + 1 + s->waveBuf * 160);
        REG_DMA3DAD = REG_ADDR(0x018);
        REG_DMA3CNT = 0xA2600001;
        (void)REG_DMA3CNT;
    }
    s->spinAngle += 0x20;
    if (s->bgAnimOn && ++s->bgAnimTimer > 9) {
        s->bgAnimTimer = 0;
        s->bgAnimFrame = (s->bgAnimFrame + 1) & 3;
        src = gBgAnimChars_02030C80 + s->bgAnimFrame * 0x40;
        CpuFastSet(src, (void *)(VRAM + 0x200), 0x10);
    }
    REG_IF = INTR_VBLANK;
    REG_IF = INTR_HBLANK;
    fn_0202D250();
    fn_020270F0();
    fn_0202CE1C();
}

/* The other IRQ slots (gIrqTable_0202FD00[2..8]). */
void fn_02027DDC(void)
{
}

/* With no cartridge and the port in JOY mode: hard reset (fn_02025CFC, after 30 resets). */
void fn_0202F078(void)
{
    if (CART_FIXED_96 != 0x96 && (REG_RCNT >> 14) == 3)
        __asm__ volatile("svc #0x26");      /* HardReset */
}
