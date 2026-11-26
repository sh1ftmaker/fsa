#include "gba.h"
#include "gfx2.h"

/* The 64 x 64 map buffers hold four 32 x 32 screen blocks (left/right in bit 10 of the
 * entry index, top/bottom in bit 11), as a 512 x 512 BG (size 3) wants them. A metatile is
 * 2 x 2 entries; these step one metatile and cross into the neighbouring screen block. */
static __attribute__((noinline)) u32 MetaRight(u32 pos)
{
    return ((pos + 2) & 0x1F) == 0 ? pos + 0x3E2 : pos + 2;
}

static __attribute__((noinline)) u32 MetaLeft(u32 pos)
{
    return (pos & 0x1F) == 0 ? pos - 0x3E2 : pos - 2;
}

static __attribute__((noinline)) u32 MetaDown(u32 pos)
{
    return (pos & 0x400) != ((pos + 0x40) & 0x400) ? pos + 0x440 : pos + 0x40;
}

static __attribute__((noinline)) u32 MetaUp(u32 pos)
{
    return (pos & 0x400) != ((pos - 0x40) & 0x400) ? pos - 0x440 : pos - 0x40;
}

/* Metatile id -> 2 x 2 map entries of gBgMap_0203E000 at entry index pos. */
void fn_02029C94(u32 pos, u32 id)
{
    u16 *dst = &gBgMap_0203E000[pos];
    const u16 *src = &gBgASpl_0203C000[id * 4];

    dst[0x00] = src[0];
    dst[0x01] = src[1];
    dst[0x20] = src[2];
    dst[0x21] = src[3];
}

/* The same into the other layer, gBgMap_02031000. */
void fn_02029CE4(u32 pos, u32 id)
{
    u16 *dst = &gBgMap_02031000[pos];
    const u16 *src = &gBgASpl_0203C000[id * 4];

    dst[0x00] = src[0];
    dst[0x01] = src[1];
    dst[0x20] = src[2];
    dst[0x21] = src[3];
}

/* Two metatiles side by side; layer 0 = gBgMap_0203E000, else gBgMap_02031000. */
void fn_02029D34(u32 pos, u32 a, u32 b, u32 layer)
{
    if (layer == 0) {
        fn_02029C94(pos, a);
        fn_02029C94(MetaRight(pos), b);
    } else {
        fn_02029CE4(pos, a);
        fn_02029CE4(MetaRight(pos), b);
    }
}

/* Two metatiles, one above the other. */
void fn_02029D8C(u32 pos, u32 a, u32 b, u32 layer)
{
    if (layer == 0) {
        fn_02029C94(pos, a);
        fn_02029C94(MetaDown(pos), b);
    } else {
        fn_02029CE4(pos, a);
        fn_02029CE4(MetaDown(pos), b);
    }
}

/* A row of four from the metatile left of pos. */
void fn_02029DF0(u32 pos, u32 a, u32 b, u32 c, u32 d)
{
    u32 p;

    fn_02029C94(MetaLeft(pos), a);
    fn_02029C94(pos, b);
    p = MetaRight(pos);
    fn_02029C94(p, c);
    fn_02029C94(MetaRight(p), d);
}

/* A column of four from the metatile above pos. */
void fn_02029E60(u32 pos, u32 a, u32 b, u32 c, u32 d)
{
    u32 p;

    fn_02029C94(MetaUp(pos), a);
    fn_02029C94(pos, b);
    p = MetaDown(pos);
    fn_02029C94(p, c);
    fn_02029C94(MetaDown(p), d);
}

/* A row of six from pos. */
void fn_02029EF4(u32 pos, u32 a, u32 b, u32 c, u32 d, u32 e, u32 f)
{
    u32 p;

    fn_02029C94(pos, a);
    p = MetaRight(pos);
    fn_02029C94(p, b);
    /* FIXME: the original tests pos, not p, for the screen-block edge here (so the third
     * metatile is wrong when the second one starts a block); kept as it is. */
    p = ((pos + 2) & 0x1F) == 0 ? p + 0x3E2 : p + 2;
    fn_02029C94(p, c);
    p = MetaRight(p);
    fn_02029C94(p, d);
    p = MetaRight(p);
    fn_02029C94(p, e);
    p = MetaRight(p);
    fn_02029C94(p, f);
}

/* A column of six from pos. */
void fn_02029FA4(u32 pos, u32 a, u32 b, u32 c, u32 d, u32 e, u32 f)
{
    u32 p;

    fn_02029C94(pos, a);
    p = MetaDown(pos);
    fn_02029C94(p, b);
    /* FIXME: as in fn_02029EF4 the original tests pos, not p, here */
    p = (pos & 0x400) != ((pos + 0x40) & 0x400) ? p + 0x440 : p + 0x40;
    fn_02029C94(p, c);
    p = MetaDown(p);
    fn_02029C94(p, d);
    p = MetaDown(p);
    fn_02029C94(p, e);
    p = MetaDown(p);
    fn_02029C94(p, f);
}

/* A row of six from the metatile left of pos. */
void fn_0202A074(u32 pos, u32 a, u32 b, u32 c, u32 d, u32 e, u32 f)
{
    u32 p;

    fn_02029C94(MetaLeft(pos), a);
    fn_02029C94(pos, b);
    p = MetaRight(pos);
    fn_02029C94(p, c);
    p = MetaRight(p);
    fn_02029C94(p, d);
    p = MetaRight(p);
    fn_02029C94(p, e);
    p = MetaRight(p);
    fn_02029C94(p, f);
}

/* A column of six from the metatile above pos. */
void fn_0202A124(u32 pos, u32 a, u32 b, u32 c, u32 d, u32 e, u32 f)
{
    u32 p;

    fn_02029C94(MetaUp(pos), a);
    fn_02029C94(pos, b);
    p = MetaDown(pos);
    fn_02029C94(p, c);
    p = MetaDown(p);
    fn_02029C94(p, d);
    p = MetaDown(p);
    fn_02029C94(p, e);
    p = MetaDown(p);
    fn_02029C94(p, f);
}

/* Copy the 2 x 2 entries of the metatile at src over the one at dst (gBgMap_0203E000). */
static void CopyMetatile(u32 dst, u32 src)
{
    gBgMap_0203E000[dst + 0x00] = gBgMap_0203E000[src + 0x00];
    gBgMap_0203E000[dst + 0x01] = gBgMap_0203E000[src + 0x01];
    gBgMap_0203E000[dst + 0x20] = gBgMap_0203E000[src + 0x20];
    gBgMap_0203E000[dst + 0x21] = gBgMap_0203E000[src + 0x21];
}

/* Gimmick kind, state set (the slot's flag bit is 1). */
/* no jump table: the kinds are sparse (up to 0x3EC), a table would be 4 KB */
__attribute__((optimize("no-jump-tables")))
static void DrawGimmickOn(u32 pos, u32 kind)
{
    switch (kind) {
    case 0x6B: case 0x70: case 0x75:
        fn_02029C94(pos, 0x79);
        break;
    case 0x71: fn_02029C94(pos, 0x7B); break;
    case 0x72: fn_02029C94(pos, 0x7C); break;
    case 0x5F: fn_02029C94(pos, 0x83); break;
    case 0xFA: fn_02029C94(pos, 0x5A); break;
    case 0x74: case 0x146:
        fn_02029C94(pos, 0x7D);
        break;
    case 0xAE: fn_02029C94(pos, 0xAF); break;
    case 0x19C: fn_02029C94(pos, 0x19E); break;
    case 0x19D: fn_02029C94(pos, 0x19F); break;
    case 0x10: case 0x30:
        fn_02029C94(pos, 0x10);
        break;
    case 0xAA:
        fn_02029C94(pos, 0xBC);
        fn_02029C94(MetaRight(pos), 0xBD);
        break;
    case 0x40: case 0x42: case 0x44: case 0x4E: case 0x4F:
        fn_02029C94(pos, 0x11);
        break;
    case 0x01: fn_02029C94(pos, 0x3E0); break;
    case 0x12: case 0x41:
        fn_02029C94(pos, 0x13);
        break;
    case 0x14: case 0x45: case 0x47: case 0x49: case 0x52: case 0x99: case 0x9A:
        fn_02029C94(pos, 0x15);
        break;
    case 0x50: fn_02029C94(pos, 0x51); break;
    case 0x76: fn_02029C94(pos, 0x77); break;
    case 0x3A: fn_02029C94(pos, 0x3B); break;
    case 0x3F: fn_02029C94(pos, 0x3E); break;
    case 0xBF: fn_02029C94(pos, 0xBE); break;
    case 0xAC: fn_02029C94(pos, 0x35); break;
    case 0x02: fn_02029C94(pos, 0xB8); break;
    case 0x3EC: fn_02029C94(pos, 0x3FC); break;
    case 0x81: fn_02029C94(pos, 0x9D); break;
    case 0x80: case 0xDC:
        fn_02029C94(pos, 0x9E);
        break;
    case 0x20: case 0xDD:
        fn_02029C94(pos, 0x20);
        break;
    case 0xEA: fn_02029C94(pos, 0x252); break;
    case 0xEB: fn_02029C94(pos, 0x253); break;
    case 0xEC: fn_02029C94(pos, 0x254); break;
    case 0xF9: fn_02029C94(pos, 0x25B); break;
    case 0x68: fn_02029C94(pos, 0x12); break;
    case 0x46: fn_02029C94(pos, 0x14); break;
    case 0x43: case 0x6A:
        fn_02029C94(pos, 0x50);
        break;
    case 0x48: fn_02029C94(pos, 0x52); break;
    case 0xB8: fn_02029C94(pos, 0x02); break;

    case 0x2E0: case 0x348: fn_02029D34(pos, 0x350, 0x351, 0); break;
    case 0x2F0: case 0x358: fn_02029D34(pos, 0x342, 0x343, 0); break;
    case 0x2E2: case 0x34A: fn_02029D8C(pos, 0x345, 0x355, 0); break;
    case 0x2E3: case 0x34B: fn_02029D8C(pos, 0x346, 0x356, 0); break;
    case 0x3A8: fn_02029D34(pos, 0x3B0, 0x3B1, 0); break;
    case 0x3B8: fn_02029D34(pos, 0x3A2, 0x3A3, 0); break;
    case 0x3AA: fn_02029D8C(pos, 0x3A5, 0x3B5, 0); break;
    case 0x3AB: fn_02029D8C(pos, 0x3A6, 0x3B6, 0); break;

    case 0x300: case 0x304: fn_02029DF0(pos, 0x2EA, 0x2EE, 0x2EE, 0x2EB); break;
    case 0x310: case 0x314: fn_02029DF0(pos, 0x2FA, 0x2FE, 0x2FE, 0x2FB); break;
    case 0x302: case 0x306: fn_02029E60(pos, 0x2EC, 0x2EF, 0x2EF, 0x2FC); break;
    case 0x303: case 0x307: fn_02029E60(pos, 0x2ED, 0x2FF, 0x2FF, 0x2FD); break;
    case 0x30A: fn_02029EF4(pos, 0x2EA, 0x2EE, 0x2EE, 0x2EE, 0x2EE, 0x2EB); break;
    case 0x31A: fn_02029EF4(pos, 0x2FA, 0x2FE, 0x2FE, 0x2FE, 0x2FE, 0x2FB); break;
    case 0x30C: fn_02029FA4(pos, 0x2EC, 0x2EF, 0x2EF, 0x2EF, 0x2EF, 0x2FC); break;
    case 0x30D: fn_02029FA4(pos, 0x2ED, 0x2FF, 0x2FF, 0x2FF, 0x2FF, 0x2FD); break;
    case 0x308: fn_0202A074(pos, 0x2EA, 0x2EE, 0x2EE, 0x2EE, 0x2EE, 0x2EB); break;
    case 0x318: fn_0202A074(pos, 0x2FA, 0x2FE, 0x2FE, 0x2FE, 0x2FE, 0x2FB); break;
    case 0x309: fn_0202A124(pos, 0x2EC, 0x2EF, 0x2EF, 0x2EF, 0x2EF, 0x2FC); break;
    case 0x319: fn_0202A124(pos, 0x2ED, 0x2FF, 0x2FF, 0x2FF, 0x2FF, 0x2FD); break;

    /* two-layer pieces: the second half goes into gBgMap_02031000 */
    case 0x330:
        fn_02029D34(pos, 0x338, 0x339, 0);
        fn_02029D34(MetaUp(pos), 0x328, 0x329, 1);
        break;
    case 0x322:
        fn_02029D34(pos, 0x32A, 0x32B, 0);
        fn_02029D34(MetaDown(pos), 0x33A, 0x33B, 1);
        break;
    case 0x325:
        fn_02029D8C(pos, 0x32D, 0x33D, 0);
        fn_02029D8C(MetaLeft(pos), 0x32C, 0x33C, 1);
        break;
    case 0x326:
        fn_02029D8C(pos, 0x32E, 0x33E, 0);
        fn_02029D8C(MetaRight(pos), 0x32F, 0x33F, 1);
        break;
    case 0x390:
        fn_02029D34(pos, 0x398, 0x399, 0);
        fn_02029D34(MetaUp(pos), 0x388, 0x389, 1);
        break;
    case 0x382:
        fn_02029D34(pos, 0x38A, 0x38B, 0);
        fn_02029D34(MetaDown(pos), 0x39A, 0x39B, 1);
        break;
    case 0x385:
        fn_02029D8C(pos, 0x38D, 0x39D, 0);
        fn_02029D8C(MetaLeft(pos), 0x38C, 0x39C, 1);
        break;
    case 0x386:
        fn_02029D8C(pos, 0x38E, 0x39E, 0);
        fn_02029D8C(MetaRight(pos), 0x38F, 0x39F, 1);
        break;
    case 0x30E:
        fn_02029DF0(pos, 0x2CA, 0x2CE, 0x2CE, 0x2CB);
        fn_02029DF0(MetaUp(pos), 0x2C4, 0x2C5, 0x2C5, 0x2C6);
        break;
    case 0x31E:
        fn_02029DF0(pos, 0x2DA, 0x2DE, 0x2DE, 0x2DB);
        fn_02029DF0(MetaDown(pos), 0x2D4, 0x2D5, 0x2D5, 0x2D6);
        break;
    case 0x30F:
        fn_02029E60(pos, 0x2CC, 0x2CF, 0x2CF, 0x2DC);
        fn_02029E60(MetaLeft(pos), 0x2C7, 0x2C8, 0x2C8, 0x2C9);
        break;
    case 0x31F:
        fn_02029E60(pos, 0x2CD, 0x2DF, 0x2DF, 0x2DD);
        fn_02029E60(MetaRight(pos), 0x2D7, 0x2D8, 0x2D8, 0x2D9);
        break;
    case 0x38:
        fn_02029C94(pos, 0x38);
        fn_02029CE4(MetaUp(pos), 0x39);
        break;

    /* take over the neighbouring metatile */
    case 0x26: CopyMetatile(pos, MetaDown(pos)); break;
    case 0x27: CopyMetatile(pos, MetaUp(pos)); break;
    case 0x36: CopyMetatile(pos, MetaRight(pos)); break;
    case 0x37: CopyMetatile(pos, MetaLeft(pos)); break;
    }
}

/* Gimmick kind, state clear. */
__attribute__((optimize("no-jump-tables")))
static void DrawGimmickOff(u32 pos, u32 kind)
{
    switch (kind) {
    case 0x10: case 0x30: fn_02029C94(pos, 0x30); break;
    case 0xAE: fn_02029C94(pos, 0xAE); break;
    case 0x12: case 0x41: fn_02029C94(pos, 0x12); break;
    case 0x14: fn_02029C94(pos, 0x14); break;
    case 0x50: fn_02029C94(pos, 0x50); break;
    case 0x52: fn_02029C94(pos, 0x52); break;
    case 0xBF: fn_02029C94(pos, 0xBF); break;
    case 0xAC: fn_02029C94(pos, 0xAC); break;
    case 0x02: fn_02029C94(pos, 0x02); break;
    case 0x3EC: fn_02029C94(pos, 0x3EC); break;
    case 0xDC: fn_02029C94(pos, 0xDC); break;
    case 0xDD: fn_02029C94(pos, 0xDD); break;
    case 0x4F: fn_02029C94(pos, 0x4F); break;
    case 0x4E: fn_02029C94(pos, 0x4E); break;
    case 0x2E0: fn_02029D34(pos, 0x2E0, 0x2E1, 0); break;
    case 0x2F0: fn_02029D34(pos, 0x2F0, 0x2F1, 0); break;
    case 0x2E2: fn_02029D8C(pos, 0x2E2, 0x2F2, 0); break;
    case 0x2E3: fn_02029D8C(pos, 0x2E3, 0x2F3, 0); break;
    case 0x300: fn_02029DF0(pos, 0x30A, 0x300, 0x301, 0x30B); break;
    case 0x310: fn_02029DF0(pos, 0x31A, 0x310, 0x311, 0x31B); break;
    case 0x302: fn_02029E60(pos, 0x30C, 0x302, 0x312, 0x31C); break;
    case 0x303: fn_02029E60(pos, 0x30D, 0x303, 0x313, 0x31D); break;
    case 0x30A: fn_02029EF4(pos, 0x30A, 0x308, 0x300, 0x301, 0x308, 0x30B); break;
    case 0x31A: fn_02029EF4(pos, 0x31A, 0x318, 0x310, 0x311, 0x318, 0x31B); break;
    case 0x30C: fn_02029FA4(pos, 0x30C, 0x309, 0x302, 0x312, 0x309, 0x31C); break;
    case 0x30D: fn_02029FA4(pos, 0x30D, 0x319, 0x303, 0x313, 0x319, 0x31D); break;
    case 0x38: fn_02029CE4(MetaUp(pos), 0); break;
    }
}

/* Draw the room's 64 gimmick slots (doors, blocks, switches ...) into the BG map buffers by
 * kind and on/off bit. Kinds 0x16/0x17 are 4-bit counters instead (a nibble of the flag
 * word per group of four slots, through fn_02029BF4); they and empty slots don't use up a
 * flag bit. */
void fn_0202A204(void)
{
    u32 flags = gGimmickFlags_03003898;
    u32 bit = 1;
    int i;

    for (i = 0; i < 64; i++) {
        int j = i;
        u32 pos, kind;

        if (i == 32) {
            flags = gGimmickFlags_03001424;
            bit = 1;
        }
        if (i > 31)
            j = i - 32;
        if (gGimmickPos_03002EA0[i] == 0xFFFF)
            continue;
        pos = gGimmickPos_03002EA0[i];
        kind = gGimmickKind_03001430[i];
        if ((u16)(kind - 0x16) <= 1) {
            u32 n = (flags & gGimmickCountMask_0202FD5C[j >> 2]) >> gGimmickCountShift_0202FD7C[j >> 2];
            fn_02029BF4(pos, gGimmickCountTileA_0202FD84[n], gGimmickCountTileB_0202FDA4[n]);
            continue;
        }
        if (flags & bit)
            DrawGimmickOn(pos, kind);
        else
            DrawGimmickOff(pos, kind);
        bit <<= 1;
    }
}
