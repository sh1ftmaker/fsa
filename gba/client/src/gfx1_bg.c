/* gfx1: BG2/BG3 scroll and the BG maps built from a room's metatile grids.
 *
 * A grid file (1024 u16 metatile ids, 4 blocks of 16 x 16, decompressed to 0x02007000) is
 * expanded with bg_a_spl (4 map entries per metatile) into 4 GBA screen blocks of 32 x 32
 * entries, block after block, which V-blank copies to 0x0600C000 / 0x0600E000 while
 * bgMapsDirty is set. */
#include "gfx1.h"

static void put_metatile(u16 *map, u32 pos, const u16 *mt)
{
    map[pos] = mt[0];
    map[pos + 1] = mt[1];
    map[pos + 32] = mt[2];
    map[pos + 33] = mt[3];
}

/* map position of the next metatile: 2 entries on, a row pair down after 16 */
static inline u32 next_pos(u32 pos)
{
    pos += 2;
    if ((pos & 0x1F) == 0)
        pos += 32;
    return pos;
}

void fn_02029214(void)
{
    fn_02029220();
}

/* this frame's BG2/BG3 scroll from the record */
void fn_02029220(void)
{
    struct State_030014F0 *s = &gState_030014F0;
    int b = s->bufSel ? 0 : 1;

    s->bgScroll[b].x = gRecord_030046C0.scrollX;
    s->bgScroll[b].y = gRecord_030046C0.scrollY;
    if (s->layer != s->prevLayer) {
        s->palDirty = 1;
        s->bgMapsDirty = 1;
    }
}

/* V-blank: BG2 and BG3 share the scroll of the buffer not being built */
void fn_02029278(void)
{
    struct State_030014F0 *s = &gState_030014F0;
    int b = s->bufSel ? 1 : 0;
    u16 x = s->bgScroll[b].x & 0x1FF;
    u16 y = s->bgScroll[b].y & 0x1FF;

    REG_BG2HOFS = x;
    REG_BG2VOFS = y;
    REG_BG3HOFS = x;
    REG_BG3VOFS = y;
}

/* grid 0 -> gBgMap_02031000 */
void fn_020292D8(void)
{
    const u16 *grid = gYazOutBuf_02007000;
    u32 pos = 0;
    int n;

    for (n = 0; n <= 0x3FF; n++) {
        put_metatile(gBgMap_02031000, pos, gBgASpl_0203C000 + (grid[n] & 0x3FFF) * 4);
        pos = next_pos(pos);
    }
}

/* metatiles that animate (fn_0202A204), if their neighbours allow (anim_pair_ok)
 * FIXME: which objects these are */
static int anim_metatile(u16 id)
{
    switch (id) {
    case 0x1 ... 0x2: case 0x10: case 0x12 ... 0x15: case 0x21 ... 0x25: case 0x30:
    case 0x38: case 0x3A: case 0x3F ... 0x49: case 0x4E ... 0x52: case 0x5F: case 0x68:
    case 0x6A ... 0x6B: case 0x70 ... 0x72: case 0x74 ... 0x76: case 0x80 ... 0x81:
    case 0x99 ... 0x9A: case 0xAA ... 0xAC: case 0xAE: case 0xB8: case 0xBF:
    case 0xDC ... 0xDD: case 0xEA ... 0xEC: case 0xF9 ... 0xFA: case 0x146:
    case 0x19C ... 0x19D: case 0x2E0: case 0x2E2 ... 0x2E3: case 0x2F0: case 0x300:
    case 0x302 ... 0x304: case 0x306 ... 0x30A: case 0x30C ... 0x310: case 0x314:
    case 0x318 ... 0x31A: case 0x31E ... 0x31F: case 0x322: case 0x325 ... 0x326:
    case 0x330: case 0x348: case 0x34A ... 0x34B: case 0x358: case 0x382:
    case 0x385 ... 0x386: case 0x390: case 0x3A8: case 0x3AA ... 0x3AB: case 0x3B8:
    case 0x3EC:
        return 1;
    default:
        return 0;
    }
}

/* the grid index of a neighbour, crossing into the next 16 x 16 block */
static inline u32 nb_vert(u32 n, int down)
{
    u32 m = down ? n + 0x10 : n - 0x10;
    if ((n & 0x100) != (m & 0x100))
        return down ? n + 0x110 : n - 0x110;
    return m;
}

/* parts of multi-metatile objects animate only next to their other part */
static int anim_pair_ok(u16 id)
{
    switch (id) {
    case 0x300: return gNbLeft_03005B2C == 0x30A;
    case 0x310: return gNbLeft_03005B2C == 0x31A;
    case 0x302: return gNbUp_03005B18 == 0x30C;
    case 0x303: return gNbUp_03005B18 == 0x30D;
    case 0x30A: return gNbRight2_03005B40 == 0x300;
    case 0x31A: return gNbRight2_03005B40 == 0x310;
    case 0x30C: return gNbDown2_03005B24 == 0x302;
    case 0x30D: return gNbDown2_03005B24 == 0x303;
    case 0x304: return gNbLeft_03005B2C == 0x30A;
    case 0x314: return gNbLeft_03005B2C == 0x31A;
    case 0x306: return gNbUp_03005B18 == 0x30C;
    case 0x307: return gNbUp_03005B18 == 0x30D;
    case 0x308: return gNbLeft_03005B2C == 0x30A;
    case 0x318: return gNbLeft_03005B2C == 0x31A;
    case 0x309: return gNbUp_03005B18 == 0x30C;
    case 0x319: return gNbUp_03005B18 == 0x30D;
    case 0x330: return gNbRight_03005B30 == 0x331;
    case 0x322: return gNbRight_03005B30 == 0x323;
    case 0x325: return gNbDown_03005B20 == 0x335;
    case 0x326: return gNbDown_03005B20 == 0x336;
    case 0x30E: return gNbLeft_03005B2C == 0x330;
    case 0x31E: return gNbLeft_03005B2C == 0x322;
    case 0x30F: return gNbUp_03005B18 == 0x325;
    case 0x31F: return gNbUp_03005B18 == 0x326;
    default: return 1;
    }
}

/* grid 1 -> gBgMap_0203E000, and the list of its animated metatiles: map position and
 * id from the front, ids 0x16-0x17 every 4th slot from 60 down, ids 0x26/0x27/0x36/0x37
 * with their neighbour (id 0x20) */
void fn_02029344(void)
{
    const u16 *grid = gYazOutBuf_02007000;
    u16 *pos2 = gGimmickPos_03002EA0, *ids = gGimmickKind_03001430;
    u32 pos = 0;
    u16 nA = 0, nB = 60;
    u32 n;
    int i;

    for (i = 0; i < 64; i++) {
        pos2[i] |= 0xFFFF;
        ids[i] |= 0xFFFF;
    }
    for (n = 0; n <= 0x3FF; n++) {
        u16 id = grid[n];

        put_metatile(gBgMap_0203E000, pos, gBgASpl_0203C000 + (id & 0x3FFF) * 4);
        if (id == 0x16 || id == 0x17) {
            pos2[nB] = pos;
            ids[nB] = id;
            nB -= 4;
        } else if (id == 0x26 || id == 0x27 || id == 0x36 || id == 0x37) {
            u32 other;

            pos2[nA] = pos;
            ids[nA] = id;
            if (id == 0x26) {           /* the one above */
                if ((pos & 0x400) != ((pos - 0x40) & 0x400))
                    other = pos - 0x440;
                else
                    other = pos - 0x40;
            } else if (id == 0x27) {    /* the one below */
                if ((pos & 0x400) != ((pos + 0x40) & 0x400))
                    other = pos + 0x440;
                else
                    other = pos + 0x40;
            } else if (id == 0x36) {    /* the one to the left */
                if ((pos & 0x1F) == 0)
                    other = pos - 0x3E2;
                else
                    other = pos - 2;
            } else {                    /* the one to the right */
                if (((pos + 2) & 0x1F) == 0)
                    other = pos + 0x3E2;
                else
                    other = pos + 2;
            }
            pos2[nA + 1] = other;
            ids[nA + 1] = 0x20;
            nA += 2;
        } else if (anim_metatile(id)) {
            u32 r;

            gNbUpIdx_03005B44 = nb_vert(n, 0);
            gNbLeftIdx_03005B3C = (n & 0xF) == 0 ? n - 0xF1 : n - 1;
            gNbDownIdx_03005B38 = nb_vert(n, 1);
            gNbDown2Idx_03005B28 = nb_vert(gNbDownIdx_03005B38, 1);
            gNbRightIdx_03005B34 = ((n + 1) & 0xF) == 0 ? n + 0xF1 : n + 1;
            r = gNbRightIdx_03005B34;
            gNbRight2Idx_03005B1C = ((r + 1) & 0xF) == 0 ? r + 0xF1 : r + 1;
            /* FIXME: at the grid's edges these read outside it, as the original does */
            gNbUp_03005B18 = grid[(s32)gNbUpIdx_03005B44];
            gNbDown_03005B20 = grid[(s32)gNbDownIdx_03005B38];
            gNbLeft_03005B2C = grid[(s32)gNbLeftIdx_03005B3C];
            gNbRight_03005B30 = grid[(s32)gNbRightIdx_03005B34];
            gNbDown2_03005B24 = grid[(s32)gNbDown2Idx_03005B28];
            gNbRight2_03005B40 = grid[(s32)gNbRight2Idx_03005B1C];
            if (anim_pair_ok(id)) {
                pos2[nA] = pos;
                ids[nA] = id;
                nA++;
            }
        }
        pos = next_pos(pos);
    }
}

/* fn_0202A204: replace the metatile at `pos` (and the one above it) in grid 0's map */
void fn_02029BF4(u32 pos, u32 upper, u32 lower)
{
    u32 above;

    if ((pos & 0x400) != ((pos - 0x40) & 0x400))
        above = (u16)(pos - 0x440);
    else
        above = (u16)(pos - 0x40);
    put_metatile(gBgMap_02031000, above, gBgASpl_0203C000 + upper * 4);
    put_metatile(gBgMap_02031000, pos, gBgASpl_0203C000 + lower * 4);
}
