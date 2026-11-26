#include "gba.h"
#include "gfx2.h"

/* BG screen block 21 (0x0600A800), where the number next to the player is drawn. */
#define BG_MAP_SB21 ((vu16 *)(VRAM + 0xA800))

/* Character tiles of the number's two 8 x 16 digits (tile = address / 32 from VRAM). */
#define NUM_TILE_TENS   0x30E
#define NUM_TILE_ONES   0x30F
#define NUM_TILE_BOTTOM 0x10            /* the bottom half sits one tile row (16 tiles) lower */
#define NUM_CHARS_TENS_TOP    ((void *)(VRAM + NUM_TILE_TENS * 32))
#define NUM_CHARS_TENS_BOTTOM ((void *)(VRAM + (NUM_TILE_TENS + NUM_TILE_BOTTOM) * 32))
#define NUM_CHARS_ONES_TOP    ((void *)(VRAM + NUM_TILE_ONES * 32))
#define NUM_CHARS_ONES_BOTTOM ((void *)(VRAM + (NUM_TILE_ONES + NUM_TILE_BOTTOM) * 32))

#define CPU_FAST_SET_COPY_TILE 8        /* CpuFastSet: 8 words, copy */

/* The HUD's copy of the number: 2 x 2 cells at column 14, row 4. */
#define HUD_NUM 0x8E

/* Clear the HUD copy of the number. */
void fn_0202B0EC(void)
{
    gHudMap_03003CA0[HUD_NUM] = 0;
    gHudMap_03003CA0[HUD_NUM + 0x20] = 0;
    gHudMap_03003CA0[HUD_NUM + 1] = 0;
    gHudMap_03003CA0[HUD_NUM + 0x21] = 0;
}

/* Clear the number next to the player (screen block 21), if drawn. */
void fn_0202B114(void)
{
    struct ClientState_030014F0 *s = &gState_030014F0;

    if (s->field_0x26 != 0x1E) {
        BG_MAP_SB21[s->field_0x26] = 0;
        BG_MAP_SB21[s->field_0x26 + 0x20] = 0;
        BG_MAP_SB21[s->field_0x26 + 1] = 0;
        BG_MAP_SB21[s->field_0x26 + 0x21] = 0;
        s->field_0x26 = 0x1E;
    }
}

/* Copy one 4bpp tile, colour 15 -> 14 and 14 -> 1 (the digits drawn over the field). */
void fn_0202B15C(const u16 *src, vu16 *dst)
{
    int i, k;

    for (i = 0; i < 16; i++) {
        u16 px = *src++;
        u16 mask = 0xF, c15 = 0xF, c14 = 0xE, c1 = 1;

        for (k = 3; k >= 0; k--) {
            u16 nib = px & mask;

            if (nib == c15)
                px = (px & ~mask) | c14;
            else if (nib == c14)
                px = (px & ~mask) | c1;
            mask <<= 4;
            c15 <<= 4;
            c14 <<= 4;
            c1 <<= 4;
        }
        *dst++ = px;
    }
}

/* The 1-2 digit number (field_0x24): hidden, in the HUD at (14, 4), or on screen block 21
 * above the player in palette 6 + player. */
void fn_0202B1CC(void)
{
    struct ClientState_030014F0 *s = &gState_030014F0;
    u16 n = s->field_0x24;
    u16 tens, ones;

    if (n == 0 || (s->field_0x47 & 1)) {
        fn_0202B0EC();
        fn_0202B114();
        return;
    }

    if (s->field_0x48 & 0x40) {
        if (n > 9) {
            n = s->field_0x24;
            tens = n / 10;
            ones = n % 10;
            CpuFastSet(FONT_DIGITS_TOP + tens * 32, NUM_CHARS_TENS_TOP, CPU_FAST_SET_COPY_TILE);
            CpuFastSet(FONT_DIGITS_BOTTOM + tens * 32, NUM_CHARS_TENS_BOTTOM, CPU_FAST_SET_COPY_TILE);
            CpuFastSet(FONT_DIGITS_TOP + ones * 32, NUM_CHARS_ONES_TOP, CPU_FAST_SET_COPY_TILE);
            CpuFastSet(FONT_DIGITS_BOTTOM + ones * 32, NUM_CHARS_ONES_BOTTOM, CPU_FAST_SET_COPY_TILE);
            fn_0202B114();
            gHudMap_03003CA0[HUD_NUM] = NUM_TILE_TENS;
            gHudMap_03003CA0[HUD_NUM + 0x20] = NUM_TILE_TENS + NUM_TILE_BOTTOM;
        } else {
            ones = s->field_0x24 % 10;
            CpuFastSet(FONT_DIGITS_TOP + ones * 32, NUM_CHARS_ONES_TOP, CPU_FAST_SET_COPY_TILE);
            CpuFastSet(FONT_DIGITS_BOTTOM + ones * 32, NUM_CHARS_ONES_BOTTOM, CPU_FAST_SET_COPY_TILE);
            fn_0202B114();
            gHudMap_03003CA0[HUD_NUM] = 0;
            gHudMap_03003CA0[HUD_NUM + 0x20] = 0;
        }
        gHudMap_03003CA0[HUD_NUM + 1] = NUM_TILE_ONES;
        gHudMap_03003CA0[HUD_NUM + 0x21] = NUM_TILE_ONES + NUM_TILE_BOTTOM;
        return;
    }

    if (s->field_0x26 == 0x1E) {
        /* first frame: two rows above the player's cell */
        s->field_0x26 = s->field_0x0A >> 3;
        if (s->field_0x26 > 2)
            s->field_0x26 -= 2;
        s->field_0x26 = (s->field_0x26 << 5) + (s->field_0x08 >> 3);
    }
    if (s->field_0x24 > 9) {
        n = s->field_0x24;
        tens = n / 10;
        ones = n % 10;
        fn_0202B15C((const u16 *)(FONT_DIGITS_TOP + tens * 32), NUM_CHARS_TENS_TOP);
        fn_0202B15C((const u16 *)(FONT_DIGITS_BOTTOM + tens * 32), NUM_CHARS_TENS_BOTTOM);
        fn_0202B15C((const u16 *)(FONT_DIGITS_TOP + ones * 32), NUM_CHARS_ONES_TOP);
        fn_0202B15C((const u16 *)(FONT_DIGITS_BOTTOM + ones * 32), NUM_CHARS_ONES_BOTTOM);
        fn_0202B0EC();
        BG_MAP_SB21[s->field_0x26] = ((gRecord_030046C0.field_0x2C + 6) << 12) | NUM_TILE_TENS;
        BG_MAP_SB21[s->field_0x26 + 0x20] =
            ((gRecord_030046C0.field_0x2C + 6) << 12) | (NUM_TILE_TENS + NUM_TILE_BOTTOM);
    } else {
        ones = s->field_0x24 % 10;
        fn_0202B15C((const u16 *)(FONT_DIGITS_TOP + ones * 32), NUM_CHARS_ONES_TOP);
        fn_0202B15C((const u16 *)(FONT_DIGITS_BOTTOM + ones * 32), NUM_CHARS_ONES_BOTTOM);
        fn_0202B0EC();
        BG_MAP_SB21[s->field_0x26] = 0;
        BG_MAP_SB21[s->field_0x26 + 0x20] = 0;
    }
    BG_MAP_SB21[s->field_0x26 + 1] = ((gRecord_030046C0.field_0x2C + 6) << 12) | NUM_TILE_ONES;
    BG_MAP_SB21[s->field_0x26 + 0x21] =
        ((gRecord_030046C0.field_0x2C + 6) << 12) | (NUM_TILE_ONES + NUM_TILE_BOTTOM);
}

/* BG map entry: tile | hflip 0x400 | vflip 0x800 | palette << 12 */
#define HUD_TILE_HEART_FULL  0x132B       /* 4 quarters; 0x132C-0x132E = 3, 2, 1 */
#define HUD_TILE_HEART_EMPTY 0x132F
#define HUD_TILE_COUNTER     0x132A       /* the icon before the counter's digits */
#define HUD_TILE_DIGIT0      0x1320
#define HUD_TILE_MINUS       0x134B

/* The HUD on gHudMap_03003CA0: the item box (columns 26-29, rows 0-3) with its icon, ten
 * hearts at row 1 from column 2, and the counter (field_0x22) at row 2 from column 1. */
void fn_0202B4AC(void)
{
    struct ClientState_030014F0 *s = &gState_030014F0;
    u16 *map = gHudMap_03003CA0;
    u16 digits[4];
    u16 *p;
    int i, life, part, n, q, neg, shown;

    for (i = 0; i < 4; i++)
        map[gItemIconCells_0202FE34[i]] = gItemIcons_0202FDC4[s->field_0x34][i];

    map[0x1A] = 0x35B;
    map[0x1B] = 0x359;
    map[0x1C] = 0x359;
    map[0x1D] = 0x75B;
    map[0x3A] = 0x35A;
    map[0x3D] = 0x75A;
    map[0x5A] = 0x35A;
    map[0x5D] = 0x75A;
    map[0x7A] = 0xB5B;
    map[0x7B] = 0xB59;
    map[0x7C] = 0xB59;
    map[0x7D] = 0xF5B;

    life = s->field_0x37;
    part = s->field_0x35;
    p = &map[0x22];
    for (i = 9; i >= 0; i--, p++) {
        if (life == 0) {
            *p = 0;
            continue;
        }
        switch (part) {
        case 0: *p = HUD_TILE_HEART_EMPTY; break;
        case 1: *p = HUD_TILE_HEART_EMPTY - 1; part = 0; break;
        case 2: *p = HUD_TILE_HEART_EMPTY - 2; part = 0; break;
        case 3: *p = HUD_TILE_HEART_EMPTY - 3; part = 0; break;
        default: *p = HUD_TILE_HEART_FULL; part -= 4; break;
        }
        life -= 4;
    }

    digits[0] = HUD_TILE_COUNTER;
    neg = 0;
    if (s->field_0x22 > 9999) {
        n = 9999;
    } else if (s->field_0x22 < 0) {
        neg = 1;
        n = -s->field_0x22;
    } else {
        n = s->field_0x22;
    }

    /* leading zeros blank; the minus sign goes just before the first digit shown */
    shown = 0;
    q = n / 1000;
    n = n % 1000;
    if (q == 0) {
        digits[1] = 0;
    } else {
        digits[1] = q + HUD_TILE_DIGIT0;
        shown = 1;
        if (neg) {
            digits[0] = HUD_TILE_MINUS;
            neg = 0;
        }
    }
    q = n / 100;
    n = n % 100;
    if (q == 0 && !shown) {
        digits[2] = 0;
    } else {
        digits[2] = q + HUD_TILE_DIGIT0;
        shown = 1;
        if (neg) {
            digits[1] = HUD_TILE_MINUS;
            neg = 0;
        }
    }
    q = n / 10;
    n = n % 10;
    if (q == 0 && !shown) {
        digits[3] = 0;
    } else {
        digits[3] = q + HUD_TILE_DIGIT0;
        if (neg) {
            digits[2] = HUD_TILE_MINUS;
            neg = 0;
        }
    }
    map[0x45] = n + HUD_TILE_DIGIT0;
    if (neg)
        digits[3] = HUD_TILE_MINUS;
    for (i = 0; i < 4; i++)
        map[0x41 + i] = digits[i];
}
