/* gfx1: file loads into palettes / VRAM, the BG maps built from the metatile grids, the
 * display-register shadows (fades, windows, the line wave), the OAM shadow and its affine
 * matrices, and the sprites drawn from the SOB frame files (0x02026D70-0x02029C93). */
#ifndef GFX1_H
#define GFX1_H
#include "client.h"

/* ---- hardware bits used here ---- */
#define DISPCNT_BG0      0x0100
#define DISPCNT_BG1      0x0200
#define DISPCNT_BG2      0x0400
#define DISPCNT_BG3      0x0800
#define DISPCNT_OBJ      0x1000
#define DISPCNT_WIN0     0x2000

/* OAM attribute bits (GBATEK) */
#define ATTR0_Y          0x00FF
#define ATTR0_AFFINE     0x0100
#define ATTR0_DOUBLE     0x0200
#define ATTR0_MODE_MASK  0x0C00
#define ATTR0_BLEND      0x0400   /* OBJ mode 1: semi-transparent */
#define ATTR0_MOSAIC     0x1000
#define ATTR0_SHAPE(a0)  ((a0) >> 14)
#define ATTR1_X          0x01FF
#define ATTR1_MATRIX_MASK 0x3E00
#define ATTR1_HFLIP      0x1000
#define ATTR1_VFLIP      0x2000
#define ATTR1_SIZE(a1)   ((a1) >> 14)
#define ATTR2_TILE       0x03FF
#define ATTR2_PRIO_MASK  0x0C00
#define ATTR2_PRIO(p)    ((p) << 10)
#define ATTR2_PAL_MASK   0xF000
#define ATTR2_PAL(p)     ((p) << 12)

typedef struct OamEntry {
    u16 attr0, attr1, attr2;
    s16 attr3;                  /* every 4th entry's attr3 holds one affine parameter */
} OamEntry;

/* State_030014F0, Record_030046C0, SpriteWord, PlayerWord, the file transfer: client.h */

/* the streaming Yaz0 decoder's state (fn_0202CCC4, gfx2.h) */
extern s32 gYazOut_03005C3C;            /* bytes decoded so far */
extern u8 gYazMask_03005C40;
extern u8 *gYazDst_03005C44;
extern s32 gYazIn_03005C48;
extern const u8 *gYazSrc_03005C4C;
extern u8 gYazCode_03005C50;
extern s32 gYazOutSize_03005C54;
#define gYazOutBuf_02007000 ((u16 *)0x02007000)  /* where a compressed file is decoded to */

/* palette buffers, 256 colours each; the V-blank handler copies one pair to palette RAM */
extern u16 gBgPalA_03004D10[256];
extern u16 gBgPalB_03001540[256];
extern u16 gObjPalA_030044B0[256];
extern u16 gObjPalB_03001220[256];

/* OAM: the shadow built each frame and the two buffers V-blank copies to OAM */
extern OamEntry gOam_03004900[128];
extern OamEntry gOamBufA_03001F60[128];  /* written when bufSel is set */
extern OamEntry gOamBufB_030038A0[128];
/* player characters to copy into OBJ VRAM in V-blank: [slot][bufSel ? 0 : 1] */
struct ObjTileCopy { const u8 *src; u8 *dst; };
extern struct ObjTileCopy gObjTileCopies_03005720[16][2];

/* the room's 64 gimmick slots, found in grid 1 by fn_02029344 (gfx2.h; fn_0202A204) */
extern u16 gGimmickPos_03002EA0[64];    /* map position; 0xFFFF = empty */
extern u16 gGimmickKind_03001430[64];   /* the metatile id */
/* neighbours of the metatile fn_02029344 is checking */
extern u16 gNbUp_03005B18, gNbDown_03005B20, gNbDown2_03005B24, gNbLeft_03005B2C,
    gNbRight_03005B30, gNbRight2_03005B40;
extern u32 gNbRight2Idx_03005B1C, gNbDown2Idx_03005B28, gNbRightIdx_03005B34,
    gNbDownIdx_03005B38, gNbLeftIdx_03005B3C, gNbUpIdx_03005B44;

/* EWRAM buffers past the image */
#define gBgAnimChars_02030C80 ((u32 *)0x02030C80)  /* 4 frames x 2 characters */
#define gWaveLinesA_02030D80  ((u16 *)0x02030D80)  /* 160 lines, -> BG2/BG3 HOFS by DMA */
#define gWaveLinesB_02030EC0  ((u16 *)0x02030EC0)
#define gObjChars_02030000    ((const u8 *)0x02030000)  /* tile n at +n*32; 512+ = player_sch */
#define gPlayerSob_02010000   ((const u16 *)0x02010000)
#define gEnemySob_02018E00    ((const u16 *)0x02018E00)
#define gEnemySob_02021000    ((const u16 *)0x02021000)

/* the BG map buffers (also gfx2.h) */
extern u16 gBgMap_02031000[0x1000];     /* grid 0: 4 screen blocks -> 0x0600C000 */
extern u16 gBgMap_0203E000[0x1000];     /* grid 1: 4 screen blocks -> 0x0600E000 */
extern u16 gBgASpl_0203C000[];          /* bg_a_spl: 4 map entries a metatile id */

/* read-only tables in the image */
extern const u8 gSoundIds_0202FCD0[17];
extern const u8 gSoundPrio_0202FCE3[16];
extern const u32 gOamHidden_0202FD24[2];
extern const s16 gObjWidth_0202FD2C[];      /* [shape * 4 + size] */
extern const s16 gObjHeight_0202FD44[];
extern const s16 gSine_0202FE44[320];        /* 256 = 1.0; cosine at +64 */

/* ---- functions ---- */
void fn_02026D70(void);
void fn_02026D88(void);
void fn_02026DA0(void);
void fn_02026F3C(void);
void fn_020270F0(void);
void fn_02027150(u8 id);
u16 fn_02027178(u16 dispcnt);
void fn_0202724C(void);
void fn_020273B0(void);
void fn_02027484(u16 *lines, u8 phase, u16 amp);
void fn_020274D8(void);
void fn_02027530(void);
void fn_02027624(u8 kind);
void fn_02027A78(u8 kind);
void fn_02027DE0(void);
void fn_02028078(void);
void fn_020280C8(void);
void fn_0202812C(const u16 *src, u16 *dst);
void fn_02028140(void);
int fn_0202816C(const SpriteWord *w);
int fn_02028210(int player);
void fn_02028254(SpriteWord *w, const u16 *sob, int unused);
void fn_020285C8(struct ObjTileCopy *copy, OamEntry *o, u8 slot);
void fn_02028630(int player);
void fn_02028B44(SpriteWord *w);
void fn_02028E7C(SpriteWord *w);
void fn_02028F40(void);
void fn_02029214(void);
void fn_02029220(void);
void fn_02029278(void);
void fn_020292D8(void);
void fn_02029344(void);
void fn_02029BF4(u32 pos, u32 upper, u32 lower);
#endif
