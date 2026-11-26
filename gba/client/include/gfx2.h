/* gfx2: the BG map builders (room gimmicks into the metatile maps), the HUD (life, counter,
 * item box), the message window and its glyph renderer, and the streaming Yaz0 decoder.
 * fn_02029C94 .. fn_0202CCC4. */
#ifndef GFX2_H
#define GFX2_H
#include "gba.h"
#include "client.h"
#include "gfx1.h"   /* gBgMap_*, gBgASpl_0203C000, gGimmick*, fn_02029BF4, fn_02027150 */

/* ---- BG (the map buffers are in gfx1.h; gHudMap_03003CA0 in client.h) ---- */

extern const u32 gGimmickCountMask_0202FD5C[8];
extern const u8 gGimmickCountShift_0202FD7C[8];
extern const u16 gGimmickCountTileA_0202FD84[16];
extern const u16 gGimmickCountTileB_0202FDA4[16];
extern const u16 gItemIcons_0202FDC4[14][4];
extern const u8 gItemIconCells_0202FE34[4];
extern const u16 gMsgSounds_0202FE38[6];

/* The message text: read through a volatile view (the original reloads each code for every
 * comparison, as for a volatile buffer the link fills). */
#define MSG_TEXT ((vu16 *)gMsgText_030025A0)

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
