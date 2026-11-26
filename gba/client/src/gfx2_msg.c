#include "gba.h"
#include "gfx2.h"

/* The message window: rows 12-19 of gHudMap_03003CA0, a frame around three lines of 28
 * cells (columns 1-28). A cell is 8 x 16: a top tile and the tile one tile row (16 tiles,
 * 0x200 bytes) below it, from tile 0x34C (0x06006980) on. */
#define MSG_CHARS_TOP    (VRAM + 0x6980)
#define MSG_CHARS_BOTTOM (VRAM + 0x6B80)
#define MSG_LINE_CELLS   28
#define MSG_FIRST_TILE   0x34C

#define CPU_FAST_SET_COPY_TILE 8          /* CpuFastSet: 8 words, copy */

/* The next cell's tile address: 16 tiles a row, two rows (top, bottom) a line of cells. */
static inline u32 NextCell(u32 addr)
{
    return (addr & 0x1FF) > 0x1DF ? addr + 0x220 : addr + 0x20;
}

/* Blank all 84 cells (3 lines x 28). */
void fn_0202B718(void)
{
    u32 dst = MSG_CHARS_TOP;
    int i;

    for (i = 83; i >= 0; i--) {
        CpuFastSet(FONT_BLANK_TOP, (void *)dst, CPU_FAST_SET_COPY_TILE);
        CpuFastSet(FONT_BLANK_BOTTOM, (void *)(dst + 0x200), CPU_FAST_SET_COPY_TILE);
        if ((dst & 0x1FF) == 0x1E0)
            dst += 0x220;
        else
            dst += 0x20;
    }
}

/* One pixel byte (two 4bpp pixels): colour a1 -> b1 and a2 -> b2 in each nibble, hi and
 * lo with their own pairs. */
static inline u8 Recolor(u8 px, int hi_a1, int hi_b1, int hi_a2, int hi_b2,
                         int lo_a1, int lo_b1, int lo_a2, int lo_b2)
{
    int hi = (px & 0xF0) >> 4;
    int lo = px & 0xF;
    int out;

    if (hi == hi_a1)
        out = hi_b1 << 4;
    else if (hi == hi_a2)
        out = hi_b2 << 4;
    else
        out = hi << 4;
    if (lo == lo_a1)
        out |= lo_b1;
    else if (lo == lo_a2)
        out |= lo_b2;
    else
        out |= lo;
    return out;
}

static void RecolorGlyph(int hi_a1, int hi_b1, int hi_a2, int hi_b2,
                         int lo_a1, int lo_b1, int lo_a2, int lo_b2,
                         int blo_a2, int blo_b2)
{
    u8 *top = gGlyphTop_03005BD0;
    u8 *bot = gGlyphBottom_03005C00;
    int i;
    u8 v;

    for (i = 0; i < 32; i++) {
        v = Recolor(top[i], hi_a1, hi_b1, hi_a2, hi_b2, lo_a1, lo_b1, lo_a2, lo_b2);
        if (v != 0)
            top[i] = v;
        v = Recolor(bot[i], hi_a1, hi_b1, hi_a2, hi_b2, lo_a1, lo_b1, blo_a2, blo_b2);
        if (v != 0)
            bot[i] = v;
    }
}

/* Draw one 8 x 16 glyph (its top tile at glyph, the bottom one 0x200 later) into the next
 * cell, coloured by gMsgColor_03005C34. A glyph outside the font is drawn blank. Colour
 * modes: 0 none; 1, 3, 5, 7, 9 colour the next two glyphs (a two-cell button icon: 3 = 11/12
 * -> 9/10, 5 = -> 7/8, 7 = -> 5/6, 1 and 9 none) and then fall back to the saved mode;
 * 11-14 stay (15 -> 12, 13, 8, 2). */
void fn_0202B770(const u8 *glyph)
{
    const u8 *top, *bottom;
    int effect = 0;
    int i;

    if ((u32)glyph - (u32)gFont_02038000 > 0x3DE0)
        glyph = FONT_BLANK_TOP;
    top = glyph;
    bottom = glyph + 0x200;
    for (i = 0; i < 32; i++) {
        gGlyphTop_03005BD0[i] = top[i];
        gGlyphBottom_03005C00[i] = bottom[i];
    }

    switch (gMsgColor_03005C34) {
    case 1: case 9:
        gMsgColor_03005C34++;
        break;
    case 2: case 10:
        gMsgColor_03005C34 = gMsgSavedColor_03005BC0;
        break;
    case 3: case 5: case 7:
        effect = gMsgColor_03005C34;
        gMsgColor_03005C34++;
        break;
    case 4: case 6: case 8:
        effect = gMsgColor_03005C34 - 1;
        gMsgColor_03005C34 = gMsgSavedColor_03005BC0;
        break;
    case 11: case 12: case 13: case 14:
        effect = gMsgColor_03005C34;
        break;
    }

    switch (effect) {
    case 3:
        /* FIXME: the bottom tile's low nibbles map 10 -> 6 instead of 12 -> 10, as in the
         * original */
        RecolorGlyph(0xB, 0x9, 0xC, 0xA, 0xB, 0x9, 0xC, 0xA, 0xA, 0x6);
        break;
    case 5:
        RecolorGlyph(0xB, 0x7, 0xC, 0x8, 0xB, 0x7, 0xC, 0x8, 0xC, 0x8);
        break;
    case 7:
        RecolorGlyph(0xB, 0x5, 0xC, 0x6, 0xB, 0x5, 0xC, 0x6, 0xC, 0x6);
        break;
    case 11:
        RecolorGlyph(0xF, 0xC, -1, 0, 0xF, 0xC, -1, 0, -1, 0);
        break;
    case 12:
        RecolorGlyph(0xF, 0xD, -1, 0, 0xF, 0xD, -1, 0, -1, 0);
        break;
    case 13:
        RecolorGlyph(0xF, 0x8, -1, 0, 0xF, 0x8, -1, 0, -1, 0);
        break;
    case 14:
        RecolorGlyph(0xF, 0x2, -1, 0, 0xF, 0x2, -1, 0, -1, 0);
        break;
    }

    CpuFastSet(gGlyphTop_03005BD0, (void *)gMsgDstTop_03005B54, CPU_FAST_SET_COPY_TILE);
    CpuFastSet(gGlyphBottom_03005C00, (void *)gMsgDstBottom_03005C38, CPU_FAST_SET_COPY_TILE);
}

/* Copy one tile (8 words) to text cell (col, row) of the window, its top (bottom == 0) or
 * bottom tile. */
void fn_0202BC58(const u32 *src, int col, int row, u8 bottom)
{
    int cell = row * MSG_LINE_CELLS + col + 0x2C;
    int tile = ((cell & 0xF0) << 1) + (cell & 0xF);
    vu32 *dst = (vu32 *)(VRAM + 0x6000 + tile * 32);
    int i;

    if (bottom)
        dst = (vu32 *)(VRAM + 0x6200 + tile * 32);
    for (i = 7; i >= 0; i--)
        *dst++ = *src++;
}

/* Text codes (u16) in gMsgText_030025A0 */
#define MSG_END_PAGE    0xFFFE  /* the last page: acknowledge instead of waiting */
#define MSG_START       0xFFFD  /* (0xFFFF is replaced by this once the window is reset) */
#define MSG_NO_SOUND    0xFFFC  /* after the start code: open without the sound */
#define MSG_NEWLINE     0xFFF0
#define MSG_COLOR_END   0xFB00

/* Render the message, a few cells a frame: until a cell has been read past the highest
 * index so far (one per frame, with sound 10), or the whole page at once after A
 * (gMsgFast_03005BC8) or when a choice is open. Sets gState_030014F0.keyBit15 (the key
 * word's bit 15 to the GameCube) when the page is full, at the end (0xFFFE) or when the
 * text runs out (index > 0x7F, 0x80 steps). */
void fn_0202BC9C(void)
{
    int sound = 0;          /* at most one sound a call */
    int start, pos, i;
    u32 c, addr;

    if (MSG_TEXT[0] == 0xFFFF) {
        /* a new message */
        gMsgColor_03005C34 = 0;
        gMsgSavedColor_03005BC0 = 0;
        gMsgPageState_03005B5C = 0;
        gMsgWait_03005BC4 = 0;
        gMsgLines_03005BF0 = 3;
        gMsgDone_03005B90 = 0;
        gMsgSteps_03005C20 = 0;
        gMsgFast_03005BC8 = 0;
        gMsgCell_03005B60 = 0;
        gMsgPos_03005B64 = 0;
        gMsgDstTop_03005B54 = MSG_CHARS_TOP;
        gMsgDstBottom_03005C38 = MSG_CHARS_BOTTOM;
        gMsgSpeed_03005B50 = 2;
        for (i = 0; i < 32; i++) {
            gMsgBuf_03005B70[i] = 0;
            gGlyphTop_03005BD0[i] = 0;
            gGlyphBottom_03005C00[i] = 0;
            gMsgBuf_03005BA0[i] = 0;
        }
    } else {
        if (gMsgDone_03005B90 == 0xFF)
            return;
        if (gMsgPos_03005B64 > 0x7F)
            return;
        if (gMsgSteps_03005C20 > 0x80)
            return;
    }

    if (MSG_TEXT[0] == 0xFFFF) {
        fn_0202B718();
        MSG_TEXT[0] = MSG_START;
        gMsgChoice_03005B58 = 0;
        if (MSG_TEXT[1] != MSG_NO_SOUND) {
            if (gMsgOpened_03005C30 == 0) {
                gMsgOpened_03005C30 = 1;
                if (!sound) {
                    fn_02027150(4);
                    sound = 1;
                }
            }
        } else if (gMsgOpened_03005C30 == 0) {
            gMsgOpened_03005C30 = 1;
        }
    }

    if (gMsgCell_03005B60 >= gMsgLines_03005BF0 * MSG_LINE_CELLS)
        goto page_done;

    do {
        start = gMsgCell_03005B60;
        if (start % MSG_LINE_CELLS == 0) {
            /* a new line */
            gMsgSpeed_03005B50 = 2;
            if (gMsgPageState_03005B5C == 1)
                gMsgPageState_03005B5C = 0;
            for (i = 0; i < 32; i++) {
                gMsgBuf_03005B70[i] = 0;
                gGlyphBottom_03005C00[i] = 0;
            }
        }

        pos = gMsgPos_03005B64;
        c = MSG_TEXT[pos];
        if (c == MSG_START) {
            gMsgPos_03005B64 = pos + 1;
            if (MSG_TEXT[pos + 1] == MSG_NO_SOUND)
                gMsgPos_03005B64 = pos + 2;
            goto next;
        }
        if (c == 0xFFF1) {
            gMsgSavedColor_03005BC0 = gMsgColor_03005C34;
            gMsgColor_03005C34 = 1;
            gMsgPos_03005B64 = pos + 1;
            goto next;
        }
        if (c == 0xFFF2) {
            gMsgSavedColor_03005BC0 = gMsgColor_03005C34;
            gMsgColor_03005C34 = 3;
            gMsgPos_03005B64 = pos + 1;
            goto next;
        }
        if (c == 0xFFF3) {
            gMsgSavedColor_03005BC0 = gMsgColor_03005C34;
            gMsgColor_03005C34 = 5;
            gMsgPos_03005B64 = pos + 1;
            goto next;
        }
        if (c == 0xFFF4) {
            gMsgSavedColor_03005BC0 = gMsgColor_03005C34;
            gMsgColor_03005C34 = 7;
            gMsgPos_03005B64 = pos + 1;
            goto next;
        }
        if (c == 0xFFF5 || c == 0xFFF6 || c == 0xFFF7 || c == 0xFFF8) {
            gMsgSavedColor_03005BC0 = gMsgColor_03005C34;
            gMsgColor_03005C34 = 9;
            gMsgPos_03005B64 = pos + 1;
            goto next;
        }
        if (c == MSG_COLOR_END) {
            gMsgColor_03005C34 = 0;
            gMsgPos_03005B64 = pos + 1;
            goto next;
        }
        if (c >= 0xFB01 && c <= 0xFB04) {
            gMsgColor_03005C34 = c - 0xFB01 + 11;
            gMsgPos_03005B64 = pos + 1;
            goto next;
        }
        if (c == MSG_END_PAGE) {
            gMsgPageState_03005B5C = 2;
            gMsgPos_03005B64 = pos + 1;
            goto next;
        }
        if (c == 0xFFB0 || c == 0xFFB2) {
            gMsgChoice_03005B58 = gMsgLines_03005BF0 == 2 ? 1 : 2;
            goto skip;
        }
        if (c == 0xFFB1 || c == 0xFFB3) {
            gMsgChoice_03005B58 = gMsgLines_03005BF0 == 2 ? 4 : 3;
            goto skip;
        }
        /* 0xFE00-0xFEBF: the three choice cursors' columns and rows */
        if (c >= 0xFE00 && c <= 0xFEBF) {
            gMsgChoicePos_03005C28[(c - 0xFE00) >> 5] = (c - 0xFE00) & 0x1F;
            gMsgPos_03005B64 = pos + 1;
            goto next;
        }
        if (c >= 0xFD00 && c <= 0xFDFF) {
            /* a sound: 0xFD00-0xFD05 from gMsgSounds_0202FE38, 0xFD0B = sound 1 */
            u32 k = (c - 0xFD00) & 0xFF;

            if (k <= 5) {
                if (!sound) {
                    fn_02027150((u8)gMsgSounds_0202FE38[k]);
                    sound = 1;
                }
            } else if (k == 0xB) {
                if (!sound) {
                    fn_02027150(1);
                    sound = 1;
                }
            }
            goto skip;
        }
        if (c >= 0xFFC0 && c <= 0xFFCF) {
            /* lines a page; 1 or 2 also move the cells one line down */
            addr = gMsgDstTop_03005B54;
            gMsgLines_03005BF0 = c - 0xFFC0;
            if (gMsgLines_03005BF0 > 2)
                goto skip;
            for (i = MSG_LINE_CELLS; i > 0; i--)
                addr = NextCell(addr);
            if (gMsgLines_03005BF0 == 2) {
                gMsgDstTop_03005B54 += 0x200;
                gMsgDstBottom_03005C38 = addr;
            } else if (gMsgLines_03005BF0 == 1) {
                gMsgDstTop_03005B54 = addr;
                gMsgDstBottom_03005C38 = addr + 0x200;
            }
            goto skip;
        }

        pos = gMsgPos_03005B64;
        c = MSG_TEXT[pos];
        if (c == MSG_NEWLINE) {
            if (gMsgPageState_03005B5C != 0)
                goto blank;
            gMsgPageState_03005B5C = 1;
            if (MSG_TEXT[pos - 1] == c) {
                /* an empty line: one blank cell, then the rest blank as usual */
                fn_0202B770(FONT_BLANK_TOP);
                gMsgDstTop_03005B54 = NextCell(gMsgDstTop_03005B54);
                gMsgDstBottom_03005C38 = NextCell(gMsgDstBottom_03005C38);
                gMsgCell_03005B60++;
            }
            goto skip;
        }
        if (gMsgPageState_03005B5C != 0) {
blank:
            /* after a newline (or the end) blank the rest of the line */
            fn_0202B770(FONT_BLANK_TOP);
            goto advance;
        }
        if (c >= 0xFFD0 && c <= 0xFFEF) {
            /* a pause of (c - 0xFFD0) / 2 blank cells, one a call */
            if (gMsgWait_03005BC4 == 0) {
                gMsgWait_03005BC4 = (int)(c - 0xFFD0) / 2;
                if (gMsgWait_03005BC4 & 1)
                    gMsgSpeed_03005B50 = 7;
                if (gMsgWait_03005BC4 == 0)
                    gMsgPos_03005B64++;
                return;
            }
            fn_0202B770(FONT_BLANK_TOP);
            if (--gMsgWait_03005BC4 <= 0)
                gMsgPos_03005B64++;
            goto advance;
        }

        /* a character: its code is the byte offset of its top tile in the font */
        fn_0202B770(gFont_02038000 + MSG_TEXT[gMsgPos_03005B64]);
        gMsgPos_03005B64++;
advance:
        if (gMsgCell_03005B60 == start || gMsgCell_03005B60 % MSG_LINE_CELLS != 0) {
            gMsgDstTop_03005B54 = NextCell(gMsgDstTop_03005B54);
            gMsgDstBottom_03005C38 = NextCell(gMsgDstBottom_03005C38);
            gMsgCell_03005B60++;
        }
        goto next;
skip:
        gMsgPos_03005B64++;
next:
        if (gMsgPos_03005B64 > gMsgDone_03005B90) {
            if (gMsgPageState_03005B5C != 2) {
                gMsgDone_03005B90 = gMsgPos_03005B64;
                if (!sound) {
                    fn_02027150(10);
                    sound = 1;
                }
            } else {
                gState_030014F0.keyBit15 = 1;
                gMsgDone_03005B90 = 0xFF;
            }
            if (gKeysNew_03002564 & 1)
                gMsgFast_03005BC8 = 1;
            if (gMsgFast_03005BC8 == 0 && gMsgChoice_03005B58 == 0)
                break;
        }
        if (gMsgPos_03005B64 > 0x7F)
            break;
        if (++gMsgSteps_03005C20 > 0x80)
            break;
    } while (gMsgCell_03005B60 < gMsgLines_03005BF0 * MSG_LINE_CELLS);

    if (gMsgCell_03005B60 < gMsgLines_03005BF0 * MSG_LINE_CELLS && gMsgPos_03005B64 <= 0x7F
        && gMsgSteps_03005C20 <= 0x80)
        return;
page_done:
    gState_030014F0.keyBit15 = 1;
}

/* The window's frame entries (rows 12 and 19, columns 0 and 29) */
#define WIN_TOP      0x180
#define WIN_BOTTOM   0x260
#define WIN_RIGHT    29

static void FillFrame(u16 tl, u16 top, u16 tr, u16 left, u16 right, u16 bl, u16 bottom, u16 br)
{
    u16 *map = gHudMap_03003CA0;
    u16 *p;
    int i;

    map[WIN_TOP] = tl;
    p = &map[WIN_TOP + 1];
    for (i = MSG_LINE_CELLS; i != 0; i--)
        *p++ = top;
    map[WIN_TOP + WIN_RIGHT] = tr;
    for (i = 0x1A0; i <= 0x25F; i += 0x20)
        map[i] = left;
    for (i = 0x1BD; i <= 0x27C; i += 0x20)
        map[i] = right;
    map[WIN_BOTTOM] = bl;
    p = &map[WIN_BOTTOM + 1];
    for (i = MSG_LINE_CELLS; i != 0; i--)
        *p++ = bottom;
    map[WIN_BOTTOM + WIN_RIGHT] = br;
}

/* Close the window: frame off, cells blank. */
void fn_0202C55C(void)
{
    FillFrame(0, 0, 0, 0, 0, 0, 0, 0);
    fn_0202B718();
    if (gMsgOpened_03005C30 == 1)
        gMsgOpened_03005C30 = 0;
}

/* Reset the message state and clear the window's entries. */
void fn_0202C614(void)
{
    int line, e;

    gMsgColor_03005C34 = 0;
    gMsgSavedColor_03005BC0 = 0;
    gMsgOpened_03005C30 = 1;
    gMsgDone_03005B90 = 0;
    gMsgChoice_03005B58 = 0;
    gMsgCell_03005B60 = 0;
    gMsgPos_03005B64 = 0;
    gMsgDstTop_03005B54 = MSG_CHARS_TOP;
    gMsgDstBottom_03005C38 = MSG_CHARS_BOTTOM;
    gMsgSpeed_03005B50 = 2;
    gMsgPageState_03005B5C = 0;
    gMsgWait_03005BC4 = 0;
    gMsgLines_03005BF0 = 3;
    gMsgFast_03005BC8 = 0;
    gMsgSteps_03005C20 = 0;
    FillFrame(0, 0, 0, 0, 0, 0, 0, 0);
    for (line = 0; line <= 2; line++) {
        for (e = line * 64 + 0x1A1; e <= line * 64 + 0x1BC; e++) {
            gHudMap_03003CA0[e] = 0;
            gHudMap_03003CA0[e + 0x20] = 0;
        }
    }
}

/* Choice k's cursor (or a blank) at gMsgChoicePos_03005C28[k]; half: the cursor sits half
 * a line lower (its top tile in a cell's bottom half). */
static void DrawChoice(int k, int selected, int half)
{
    const u32 *top = (const u32 *)(selected ? FONT_CURSOR_TOP : FONT_BLANK_TOP);
    const u32 *bot = (const u32 *)(selected ? FONT_CURSOR_BOTTOM : FONT_BLANK_BOTTOM);
    u8 *pos = gMsgChoicePos_03005C28;

    if (!half) {
        fn_0202BC58(top, pos[k * 2], pos[k * 2 + 1], 0);
        fn_0202BC58(bot, pos[k * 2], pos[k * 2 + 1], 1);
    } else {
        fn_0202BC58(top, pos[k * 2], pos[k * 2 + 1], 1);
        fn_0202BC58(bot, pos[k * 2], pos[k * 2 + 1] + 1, 0);
    }
}

static void DrawChoices(int count, int half)
{
    int sel = gState_030014F0.choice;
    int k;

    if (sel < 1 || sel > count)
        return;
    for (k = 0; k < count; k++)
        DrawChoice(k, k + 1 == sel, half);
}

/* The message window, every frame: closed (gMsgEnable_03002560 == 0), or the frame, the
 * text (not while message records 10-12 arrive) and the choice cursor, and the 84 cells'
 * tiles in the map. */
void fn_0202C780(void)
{
    u32 tile = MSG_FIRST_TILE;
    int line, e;

    if (gMsgEnable_03002560 == 0) {
        fn_0202C55C();
    } else {
        if ((u8)(gRecord_030046C0.kind - REC_MSG_START) > REC_MSG_END - REC_MSG_START
            && gState_030014F0.msgOpen) {
            fn_0202BC9C();
            switch (gMsgChoice_03005B58) {
            case 3: DrawChoices(3, 0); break;
            case 4: DrawChoices(3, 1); break;
            case 1: DrawChoices(2, 1); break;
            case 2: DrawChoices(2, 0); break;
            }
        }
        FillFrame(0x30D, 0x359, 0x70D, 0x31D, 0x71D, 0xB0D, 0xB59, 0xF0D);
    }

    for (line = 0; line <= 2; line++) {
        for (e = line * 64 + 0x1A1; e <= line * 64 + 0x1BC; e++) {
            gHudMap_03003CA0[e] = tile;
            gHudMap_03003CA0[e + 0x20] = tile + 0x10;
            tile += (tile & 0xF) == 0xF ? 0x11 : 1;
        }
    }
}
