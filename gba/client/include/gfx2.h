/* gfx2: the BG map builders (room gimmicks into the metatile maps), the HUD (life, counter,
 * item box), the message window and its glyph renderer, and the streaming Yaz0 decoder.
 * fn_02029C94 .. fn_0202CCC4. */
#ifndef GFX2_H
#define GFX2_H
#include "gba.h"

/* ---- Shared state the core agent owns (declared here until client.h has them) ---- */

/* core's: the client state block at 0x030014F0 (only the fields gfx2 uses). */
struct ClientState_030014F0 {
    u8 unk_00[0x08];
    u16 field_0x08;         /* the player's x in pixels (>> 3 = map column; fn_0202B1CC) */
    u16 field_0x0A;         /* the player's y in pixels */
    u8 unk_0C[0x22 - 0x0C];
    s16 field_0x22;         /* the HUD counter (shown clamped to 0..9999, minus sign when < 0) */
    u16 field_0x24;         /* a 1-2 digit number shown at the player or in the HUD (0 = none) */
    u16 field_0x26;         /* map index (32 x 32) where that number is drawn; 0x1E = not drawn */
    u8 unk_28[0x34 - 0x28];
    u8 field_0x34;          /* the item box's icon (index into gItemIcons_0202FDC4) */
    u8 field_0x35;          /* life in quarter hearts */
    u8 field_0x36;
    u8 field_0x37;          /* heart containers x 4 */
    u8 field_0x38;          /* the message choice cursor, 1-based */
    u8 unk_39[0x47 - 0x39];
    u8 field_0x47;          /* bit 0: hide the number */
    u8 field_0x48;          /* bit 6: the number goes into the HUD instead of next to the player */
    u8 field_0x49;          /* bit 6: a message is open */
    u8 field_0x4A;          /* bit 0: the message page is complete (fn_0202BC9C sets it) */
};
extern struct ClientState_030014F0 gState_030014F0;

/* core's: the record block at 0x030046C0 (only the fields gfx2 uses). */
struct ClientRecord_030046C0 {
    u8 unk_00[0x29];
    u8 field_0x29;          /* the current record kind (10-12 = message records) */
    u8 unk_2A[0x2C - 0x2A];
    u8 field_0x2C;          /* this GBA's player number (OBJ/BG palette 6 + n) */
};
extern struct ClientRecord_030046C0 gRecord_030046C0;

extern u8 gMsgEnable_03002560;       /* core's: 0 = no message window */
extern u16 gKeysNew_03002564;        /* core's: bit 0 = A pressed this frame (FIXME: new vs held) */
extern vu16 gMsgText_030025A0[];     /* core's: the message text the GameCube sent (u16 codes) */
extern u32 gGimmickFlags_03003898;   /* core's: per-slot on/off bits, slots 0-31 */
extern u32 gGimmickFlags_03001424;   /* core's: slots 32-63 */

/* shared with fn_02029344 (gfx1?): the room's 64 gimmick slots */
extern u16 gGimmickPos_03002EA0[64];  /* index into the 64 x 64 BG map buffers; 0xFFFF = empty */
extern u16 gGimmickKind_03001430[64];

/* ---- BG ---- */
extern u16 gBgASpl_0203C000[];       /* bg_a_spl: 4 map entries per 16 x 16 metatile id */
extern u16 gBgMap_0203E000[0x1000];  /* 64 x 64 map entries = 4 screen blocks (FIXME: which BG) */
extern u16 gBgMap_02031000[0x1000];  /* the other layer's 64 x 64 map */
extern u16 gHudMap_03003CA0[0x400];  /* a 32 x 32 screen block copy: HUD and message window */

extern const u32 gGimmickCountMask_0202FD5C[8];
extern const u8 gGimmickCountShift_0202FD7C[8];
extern const u16 gGimmickCountTileA_0202FD84[16];
extern const u16 gGimmickCountTileB_0202FDA4[16];
extern const u16 gItemIcons_0202FDC4[14][4];
extern const u8 gItemIconCells_0202FE34[4];
extern const u16 gMsgSounds_0202FE38[6];

/* ---- font (moji_english_sch at 0x02038000: 16 cells a row, a cell's bottom half one row
 * (0x200 bytes) below its top half) ---- */
extern u8 gFont_02038000[];
#define FONT_BLANK_TOP     ((const u8 *)0x02039420)
#define FONT_BLANK_BOTTOM  ((const u8 *)0x02039620)
#define FONT_CURSOR_TOP    ((const u8 *)0x02039560)
#define FONT_CURSOR_BOTTOM ((const u8 *)0x02039760)
#define FONT_DIGITS_TOP    ((const u8 *)0x0203AC00)
#define FONT_DIGITS_BOTTOM ((const u8 *)0x0203AE00)

/* ---- message renderer state (0x03005B50 ..) ---- */
extern s32 gMsgSpeed_03005B50;       /* 2, or 7 after an odd wait code (FIXME: read by whom?) */
extern u32 gMsgDstTop_03005B54;      /* VRAM address of the next cell's top tile */
extern u8 gMsgChoice_03005B58;       /* 0 none; 1/2 = two choices, 3/4 = three (1, 4: half-row) */
extern s32 gMsgPageState_03005B5C;   /* 0 text, 1 rest of the line blank (after 0xFFF0), 2 end */
extern s32 gMsgCell_03005B60;        /* cells written on this page (28 a line) */
extern s32 gMsgPos_03005B64;         /* read index into gMsgText_030025A0 */
extern u8 gMsgBuf_03005B70[32];
extern u8 gMsgDone_03005B90;         /* highest index read so far; 0xFF = page acknowledged */
extern u8 gMsgBuf_03005BA0[32];
extern u8 gMsgSavedColor_03005BC0;
extern s32 gMsgWait_03005BC4;
extern u8 gMsgFast_03005BC8;         /* A was pressed: the rest of the page at once */
extern u8 gGlyphTop_03005BD0[32];
extern s32 gMsgLines_03005BF0;       /* lines a page (3) */
extern u8 gGlyphBottom_03005C00[32];
extern s32 gMsgSteps_03005C20;       /* loop steps this page (stops at 0x80) */
extern u8 gMsgChoicePos_03005C28[6]; /* (column, row) of the three choice cursors */
extern u8 gMsgOpened_03005C30;
extern u8 gMsgColor_03005C34;        /* the glyph colour mode (fn_0202B770) */
extern u32 gMsgDstBottom_03005C38;

/* ---- Yaz0 stream state (fn_0202CCC4) ---- */
extern s32 gYazOut_03005C3C;
extern u8 gYazMask_03005C40;
extern u8 *gYazDst_03005C44;
extern s32 gYazIn_03005C48;
extern const u8 *gYazSrc_03005C4C;
extern u8 gYazCode_03005C50;
extern s32 gYazOutSize_03005C54;

/* functions elsewhere */
void fn_02029BF4(u32 pos, u32 a, u32 b);
void fn_02027150(u32 se);

/* gfx2 */
void fn_02029C94(u32 pos, u32 id);
void fn_02029CE4(u32 pos, u32 id);
void fn_02029D34(u32 pos, u32 a, u32 b, u32 layer);
void fn_02029D8C(u32 pos, u32 a, u32 b, u32 layer);
void fn_02029DF0(u32 pos, u32 a, u32 b, u32 c, u32 d);
void fn_02029E60(u32 pos, u32 a, u32 b, u32 c, u32 d);
void fn_02029EF4(u32 pos, u32 a, u32 b, u32 c, u32 d, u32 e, u32 f);
void fn_02029FA4(u32 pos, u32 a, u32 b, u32 c, u32 d, u32 e, u32 f);
void fn_0202A074(u32 pos, u32 a, u32 b, u32 c, u32 d, u32 e, u32 f);
void fn_0202A124(u32 pos, u32 a, u32 b, u32 c, u32 d, u32 e, u32 f);
void fn_0202A204(void);
void fn_0202B0EC(void);
void fn_0202B114(void);
void fn_0202B15C(const u16 *src, vu16 *dst);
void fn_0202B1CC(void);
void fn_0202B4AC(void);
void fn_0202B718(void);
void fn_0202B770(const u8 *glyph);
void fn_0202BC58(const u32 *src, int col, int row, u8 bottom);
void fn_0202BC9C(void);
void fn_0202C55C(void);
void fn_0202C614(void);
void fn_0202C780(void);
void fn_0202CCC4(int avail);
#endif
