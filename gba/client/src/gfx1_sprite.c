/* gfx1: the OAM shadow and its affine matrices, and the sprites drawn into it from the SOB
 * frame files ("SOB ": u16 frame count, u16 byte offsets of the frames, 6-byte OAM
 * entries).
 *
 * Affine matrices in the shadow (fn_02027DE0, fn_02028630):
 *   0-15  4 per player: the growing stretch (playerScale), flips in the low 2 bits
 *   16-19 2x scale (scale2x), 20-23 half height (PlayerWord.squash),
 *   24-27 spin at 3/4 size, 28-31 spin at 3/2 size (spinAngle), each with the 4 flips. */
#include "gfx1.h"

static inline int obj_width(const OamEntry *o)
{
    return gObjWidth_0202FD2C[ATTR0_SHAPE(o->attr0) * 4 + ATTR1_SIZE(o->attr1)];
}

static inline int obj_height(const OamEntry *o)
{
    return gObjHeight_0202FD44[ATTR0_SHAPE(o->attr0) * 4 + ATTR1_SIZE(o->attr1)];
}

/* the entry's flips as a matrix offset: vflip << 1 | hflip */
static inline u32 obj_flips(const OamEntry *o)
{
    return ((o->attr1 >> 13) & 1) << 1 | ((o->attr1 >> 12) & 1);
}

static inline void obj_set_matrix(OamEntry *o, u32 m)
{
    o->attr1 = (o->attr1 & ~ATTR1_MATRIX_MASK) | (m & 0x1F) << 9;
}

static inline void obj_set_palette(OamEntry *o, u32 pal)
{
    o->attr2 = (o->attr2 & ~ATTR2_PAL_MASK) | ATTR2_PAL(pal);
}

static inline void obj_set_priority(OamEntry *o, u32 prio)
{
    o->attr2 = (o->attr2 & ~ATTR2_PRIO_MASK) | ATTR2_PRIO(prio);
}

static inline void obj_set_blend(OamEntry *o)
{
    o->attr0 = (o->attr0 & ~ATTR0_MODE_MASK) | ATTR0_BLEND;
}

static inline void set_matrix(int m, s16 pa, s16 pb, s16 pc, s16 pd)
{
    gOam_03004900[m * 4 + 0].attr3 = pa;
    gOam_03004900[m * 4 + 1].attr3 = pb;
    gOam_03004900[m * 4 + 2].attr3 = pc;
    gOam_03004900[m * 4 + 3].attr3 = pd;
}

/* the frame's entries; ids past the end are clamped (fn_02028254 clamps one earlier) */
static inline const u16 *sob_frame(const u16 *sob, u32 id, const u16 **end)
{
    *end = sob + (sob[2 + id] >> 1);
    return sob + (sob[1 + id] >> 1);
}

/* Spin: rotate the entry's offset about the sprite's centre by spinAngle and use
 * matrices 24-31 (palette 7). Returns the matrix base. */
static u32 obj_spin(OamEntry *o, int *px, int *py, int scale2x)
{
    int x = *px, y = *py, nx, ny, c, sn;
    u32 m;

    o->attr0 |= ATTR0_AFFINE | ATTR0_DOUBLE;
    x += obj_width(o) / 2;
    y += obj_height(o) / 2;
    if ((o->attr1 & ATTR1_HFLIP) && x >= 0)
        x--;
    if ((o->attr1 & ATTR1_VFLIP) && y >= 0)
        y--;
    sn = gSine_0202FE44[gState_030014F0.spinAngle];
    c = gSine_0202FE44[gState_030014F0.spinAngle + 64];
    nx = (c * x - sn * y) >> 8;
    ny = (sn * x + c * y) >> 8;
    if (scale2x) {
        x = nx * 3 / 2;
        y = ny * 3 / 2;
        m = 4;
    } else {
        x = nx * 3 / 4;
        y = ny * 3 / 4;
        m = 0;
    }
    x -= obj_width(o);
    y -= obj_height(o);
    obj_set_palette(o, 7);
    *px = x;
    *py = y;
    return m + 24;
}

/* 2x scale: matrices 16-19 */
static u32 obj_scale2x(OamEntry *o, int *px, int *py)
{
    int x = *px * 2, y = *py * 2;

    o->attr0 |= ATTR0_AFFINE | ATTR0_DOUBLE;
    if ((o->attr1 & ATTR1_HFLIP) && x >= 0)
        x--;
    if ((o->attr1 & ATTR1_VFLIP) && y >= 0)
        y--;
    *px = x;
    *py = y;
    return 16;
}

/* Priority 2-3 entries of player_sob use player characters (tile 512+ = player_sch at
 * 0x02034000): queue a 16x16 copy into OBJ VRAM for V-blank and point the entry there. */
static void obj_queue_tiles(OamEntry *o)
{
    struct State_030014F0 *s = &gState_030014F0;
    int b = s->bufSel ? 0 : 1;
    u8 *count = &s->tileSlotCount[b];

    if (*count <= 15) {
        fn_020285C8(&gObjTileCopies_03005720[*count][b], o, *count);
        (*count)++;
    }
}

/* Clear the OAM shadow and write the fixed and the spin matrices. */
void fn_02027DE0(void)
{
    struct State_030014F0 *s = &gState_030014F0;
    u32 *p;
    int sn, c, c4, s4, ns4, nc4;

    for (p = (u32 *)gOam_03004900; p < (u32 *)(gOam_03004900 + 128); p += 2) {
        p[0] = gOamHidden_0202FD24[0];
        p[1] = gOamHidden_0202FD24[1];
    }
    /* 16-19: 2x, flipped; 20-23: x1, half height, flipped (pb, pc stay 0) */
    gOam_03004900[16 * 4 + 0].attr3 = 0x80;
    gOam_03004900[16 * 4 + 3].attr3 = 0x80;
    gOam_03004900[17 * 4 + 0].attr3 = -0x80;
    gOam_03004900[17 * 4 + 3].attr3 = 0x80;
    gOam_03004900[18 * 4 + 0].attr3 = 0x80;
    gOam_03004900[18 * 4 + 3].attr3 = -0x80;
    gOam_03004900[19 * 4 + 0].attr3 = -0x80;
    gOam_03004900[19 * 4 + 3].attr3 = -0x80;
    gOam_03004900[20 * 4 + 0].attr3 = 0x100;
    gOam_03004900[20 * 4 + 3].attr3 = 0x200;
    gOam_03004900[21 * 4 + 0].attr3 = -0x100;
    gOam_03004900[21 * 4 + 3].attr3 = 0x200;
    gOam_03004900[22 * 4 + 0].attr3 = 0x100;
    gOam_03004900[22 * 4 + 3].attr3 = -0x200;
    gOam_03004900[23 * 4 + 0].attr3 = -0x100;
    gOam_03004900[23 * 4 + 3].attr3 = -0x200;

    sn = gSine_0202FE44[s->spinAngle];
    c = gSine_0202FE44[s->spinAngle + 64];
    c4 = c * 4 / 3;
    s4 = sn * 4 / 3;
    ns4 = -sn * 4 / 3;
    nc4 = -c * 4 / 3;
    set_matrix(24, c4, s4, ns4, c4);
    set_matrix(25, nc4, ns4, ns4, c4);
    set_matrix(26, c4, s4, s4, nc4);
    set_matrix(27, nc4, ns4, s4, nc4);
    c4 = c * 2 / 3;
    s4 = sn * 2 / 3;
    ns4 = -sn * 2 / 3;
    nc4 = -c * 2 / 3;
    set_matrix(28, c4, s4, ns4, c4);
    set_matrix(29, nc4, ns4, ns4, c4);
    set_matrix(30, c4, s4, s4, nc4);
    set_matrix(31, nc4, ns4, s4, nc4);

    s->oamCount = 0;
    s->field_0x2f = 0;
    if (s->bufSel)
        s->tileSlotCount[0] = 0;
    else
        s->tileSlotCount[1] = 0;
}

void fn_02028078(void)
{
    gState_030014F0.bufSel = 0;
    fn_02027DE0();
    CpuFastSet(gOam_03004900, (void *)OAM, 0x100);
    CpuFastSet(gOam_03004900, gOamBufA_03001F60, 0x100);
    CpuFastSet(gOam_03004900, gOamBufB_030038A0, 0x100);
}

/* hand the finished shadow to V-blank (which shows the other buffer) and swap */
void fn_020280C8(void)
{
    struct State_030014F0 *s = &gState_030014F0;

    if (s->bufSel)
        CpuFastSet(gOam_03004900, gOamBufA_03001F60, 0x100);
    else
        CpuFastSet(gOam_03004900, gOamBufB_030038A0, 0x100);
    s->bufSel ^= 1;
}

/* copy a SOB entry (attr0-2) */
void fn_0202812C(const u16 *src, u16 *dst)
{
    dst[0] = src[0];
    dst[1] = src[1];
    dst[2] = src[2];
}

/* free the whole sprite table */
void fn_02028140(void)
{
    int i;

    for (i = 0; i < 38; i++)
        gSprites_030058A0[i].x = SPRITE_X_UNUSED;
}

/* The draw-order class of a sprite (the merge in fn_02028F40 compares it with the
 * players' layer): -1 behind everything ... 4 in front. FIXME: what the ids are. */
int fn_0202816C(const SpriteWord *w)
{
    u32 kind = w->kind;
    u32 id = w->frame;

    if (kind == 2) {
        if (id >= 0x39 && id <= 0x44)
            return 4;
        if (id <= 0x24)
            return -1;
        if (id > 0x1FF)
            return 1;
        if (SPRITE_MODE(w) == 2)
            return 1;
        return 0;
    }
    if (kind > 1)
        return 0;
    if ((id >= 0xC0 && id <= 0xD2) || (id >= 0x155 && id <= 0x157))
        return 3;
    if (id >= 0x37 && id <= 0x40)
        return 2;
    if (id == 0x3CD)
        return -1;
    if (id >= 0x2A3 && id <= 0x2A9)
        return 4;
    return kind;
}

/* a player's draw-order layer, or -1 when its flag in setMask differs from the
 * local player's */
int fn_02028210(int player)
{
    u32 flags = gState_030014F0.setMask;
    const PlayerWord *w = &gRecord_030046C0.players[player];

    if (((flags >> w->player) & 1) == ((flags >> gRecord_030046C0.selfPlayer) & 1))
        return w->layer;
    return -1;
}

/* Draw an enemy sprite (kinds 0-2) from `sob`. */
void fn_02028254(SpriteWord *w, const u16 *sob, int unused)
{
    struct State_030014F0 *s = &gState_030014F0;
    const u16 *ent, *end;
    int cls, prio2, blend;
    u32 id;

    (void)unused; /* FIXME: fn_02028E7C passes 0 or 1; the original never reads it */
    if (w->x == SPRITE_X_UNUSED)
        return;

    cls = fn_0202816C(w);
    blend = 0;
    if (cls > 2) {
        prio2 = 1;
    } else if (cls == 2) {
        prio2 = 1;
        blend = 1;
    } else {
        prio2 = 0;
    }
    if (w->kind <= 1 && w->frame == 0x3CD)
        blend = 1;

    id = w->frame;
    if (id >= sob[0])
        id = sob[0] - 1;
    for (ent = sob_frame(sob, id, &end); ent < end; ent += 3) {
        OamEntry *o;
        int x, y;
        u32 m = 0;

        if (s->oamCount < 0)
            return;
        o = &gOam_03004900[(u8)s->oamCount];
        fn_0202812C(ent, &o->attr0);
        x = (s8)o->attr1;
        y = (s8)o->attr0;

        if (SPRITE_MODE(w) == 1) {
            m = obj_spin(o, &x, &y, w->scale2x);
        } else {
            if (SPRITE_MODE(w) == 2) {
                /* vertical mirror about the sprite's origin */
                y = -y - obj_height(o);
                o->attr1 ^= ATTR1_VFLIP;
            }
            if (w->scale2x)
                m = obj_scale2x(o, &x, &y);
        }
        if (m != 0)
            obj_set_matrix(o, obj_flips(o) + m);

        x = (x + w->x) & ATTR1_X;
        y += w->y;
        o->attr1 = (o->attr1 & ~ATTR1_X) | x;
        o->attr0 = (o->attr0 & ~ATTR0_Y) | (y & ATTR0_Y);
        obj_set_priority(o, prio2 ? 2 : 3);
        if (s->effectState != 0 && s->field_0x3c == 1)
            o->attr0 |= ATTR0_MOSAIC;
        if (blend && s->field_0x47_2 != 2)
            obj_set_blend(o);
        s->oamCount++;
    }
}

/* Queue the player characters of an entry: slots 0-7 at OBJ tile 0, 8-15 at tile 448,
 * two tiles wide (V-blank also copies the row below, +0x400). */
void fn_020285C8(struct ObjTileCopy *copy, OamEntry *o, u8 slot)
{
    u32 tile;

    copy->src = gObjChars_02030000 + (o->attr2 & ATTR2_TILE) * 32;
    if (slot <= 7) {
        copy->dst = (u8 *)OBJ_VRAM + slot * 64;
        tile = slot * 2;
    } else {
        slot -= 8;
        copy->dst = (u8 *)(OBJ_VRAM + 0x3800) + slot * 64;
        tile = (slot * 2 + 0x1C0) & ATTR2_TILE;
    }
    o->attr2 = (o->attr2 & ~ATTR2_TILE) | tile;
}

/* Draw player `player` (gRecord_030046C0.players[]) from player_sob. */
void fn_02028630(int player)
{
    struct State_030014F0 *s = &gState_030014F0;
    const u16 *sob = gPlayerSob_02010000;
    PlayerWord *w = &gRecord_030046C0.players[player];
    const u16 *ent, *end;
    u32 id;

    if (w->x == SPRITE_X_UNUSED)
        return;
    id = w->frame;
    if (id > sob[0])
        id = sob[0] - 1;
    for (ent = sob_frame(sob, id, &end); ent < end; ent += 3) {
        OamEntry *o;
        int x, y, h;
        u32 p, sc;

        if (s->oamCount < 0)
            return;
        o = &gOam_03004900[(u8)s->oamCount];
        fn_0202812C(ent, &o->attr0);
        x = (s8)o->attr1;
        y = (s8)o->attr0;
        p = w->player;
        sc = s->playerScale[p];
        if (sc > 16)
            return;

        if (sc != 0) {
            /* wider by sc * 3/16 and lower by sc / 32, about the bottom (matrices 4p-4p+3) */
            OamEntry *mt = &gOam_03004900[p * 16];

            mt[0].attr3 = sc * 48 + 0x100;
            mt[3].attr3 = 0x100 - sc * 8;
            mt[4].attr3 = -0x100 - sc * 48;
            mt[7].attr3 = 0x100 - sc * 8;
            mt[8].attr3 = sc * 48 + 0x100;
            mt[11].attr3 = sc * 8 - 0x100;
            mt[12].attr3 = -0x100 - sc * 48;
            mt[15].attr3 = sc * 8 - 0x100;
            o->attr0 |= ATTR0_AFFINE | ATTR0_DOUBLE;
            h = obj_height(o);
            x = ((x + 8) << 8) / (int)(sc * 48 + 0x100) - obj_width(o);
            y += h / 2;
            y = y * (int)(sc * 16 + 0x100) / 256;
            y -= h;
            obj_set_matrix(o, p * 4 + obj_flips(o));
        } else if (w->squash) {
            o->attr0 = (o->attr0 & ~(ATTR0_AFFINE | ATTR0_DOUBLE)) | ATTR0_AFFINE;
            h = obj_height(o);
            y = (y - h / 2) / 2;
            if ((o->attr1 & ATTR1_VFLIP) && y >= -(h / 4))
                y--;
            if ((o->attr1 & ATTR1_HFLIP) && x >= 0)
                x--;
            obj_set_matrix(o, 20 + obj_flips(o));
        }

        x += w->x;
        y += w->y;
        o->attr1 = (o->attr1 & ~ATTR1_X) | (x & ATTR1_X);
        o->attr0 = (o->attr0 & ~ATTR0_Y) | (y & ATTR0_Y);

        if (((o->attr2 >> 10) & 3) > 1) {
            obj_queue_tiles(o);
            if (!((s->setMask >> w->player) & 1))
                obj_set_palette(o, 12 + w->player);
            else
                obj_set_palette(o, 7);
        } else if (!((s->setMask >> w->player) & 1)) {
            /* base-sheet characters in the player's colours */
            u32 tile = o->attr2 & ATTR2_TILE;
            if ((tile >= 16 && tile <= 25) || (tile >= 48 && tile <= 56))
                obj_set_palette(o, 12 + w->player);
        } else {
            obj_set_palette(o, 7);
        }
        if (s->field_0x49_4 && (o->attr2 & ATTR2_PAL_MASK) == ATTR2_PAL(10))
            obj_set_palette(o, 6);
        if (fn_02028210(player) > 1 && s->field_0x47_2 == 0)
            obj_set_priority(o, 2);
        else
            o->attr2 |= ATTR2_PRIO_MASK;
        if (s->effectState != 0 && s->field_0x3c == 1)
            o->attr0 |= ATTR0_MOSAIC;
        if (w->blend && s->field_0x47_2 != 2)
            obj_set_blend(o);
        s->oamCount++;
    }
}

/* Draw a sprite of kinds 3-7 from player_sob: any mode spins; palette 7 becomes
 * 12 + (kind & 3) for kinds 4-7. */
void fn_02028B44(SpriteWord *w)
{
    struct State_030014F0 *s = &gState_030014F0;
    const u16 *sob = gPlayerSob_02010000;
    const u16 *ent, *end;
    u32 id;

    id = w->frame;
    if (id > sob[0])
        id = sob[0] - 1;
    for (ent = sob_frame(sob, id, &end); ent < end; ent += 3) {
        OamEntry *o;
        int x, y;
        u32 m = 0;

        if (s->oamCount < 0)
            return;
        o = &gOam_03004900[(u8)s->oamCount];
        fn_0202812C(ent, &o->attr0);
        x = (s8)o->attr1;
        y = (s8)o->attr0;

        if (SPRITE_MODE(w) != 0)
            m = obj_spin(o, &x, &y, w->scale2x);
        else if (w->scale2x)
            m = obj_scale2x(o, &x, &y);
        if (m != 0)
            obj_set_matrix(o, obj_flips(o) + m);

        x = (x + w->x) & ATTR1_X;
        y += w->y;
        o->attr1 = (o->attr1 & ~ATTR1_X) | x;
        o->attr0 = (o->attr0 & ~ATTR0_Y) | (y & ATTR0_Y);
        if (((o->attr2 >> 10) & 3) > 1)
            obj_queue_tiles(o);
        if ((w->kind & 4) && (o->attr2 & ATTR2_PAL_MASK) == ATTR2_PAL(7))
            obj_set_palette(o, w->kind | 0xC);
        o->attr2 |= ATTR2_PRIO_MASK;
        if (s->effectState != 0 && s->field_0x3c == 1)
            o->attr0 |= ATTR0_MOSAIC;
        s->oamCount++;
    }
}

/* Draw one sprite of the table; kinds 3-7 and kind-2 ids <= 0x44 last one frame. */
void fn_02028E7C(SpriteWord *w)
{
    struct State_030014F0 *s = &gState_030014F0;
    u32 kind = w->kind;

    if (kind <= 1) {
        if ((s->layer == 1 || s->field_0x48_7) && w->frame > 0x37D)
            fn_02028254(w, gEnemySob_02018E00, 1);
        else
            fn_02028254(w, gEnemySob_02018E00, 0);
        return;
    }
    if (kind > 2) {
        fn_02028B44(w);
    } else {
        if (w->frame & 0x200) {
            /* kind 2, id + 0x200: the same frame mirrored vertically */
            w->modeLo = 0;
            w->modeHi = 1;
            w->frame &= ~0x200;
        }
        fn_02028254(w, gEnemySob_02021000, 0);
        if (w->frame > 0x44)
            return;
    }
    w->x = SPRITE_X_UNUSED;
}

static int next_used(const SpriteWord *half, int i)
{
    while (i <= 18 && half[i].x == SPRITE_X_UNUSED)
        i++;
    return i;
}

/* Build this frame's sprites: the four players and both halves of the sprite table,
 * merged front to back by class (fn_02028210 / fn_0202816C), then by y, larger y first. */
void fn_02028F40(void)
{
    struct State_030014F0 *s = &gState_030014F0;
    PlayerWord *pw = gRecord_030046C0.players;
    SpriteWord *ha = gSprites_030058A0, *hb = gSprites_030058A0 + 19;
    int i, j, n, a, b;

    for (i = 0; i < 4; i++) {
        if (s->linkBits[i] == 0)
            s->playerScale[i] = 0;
        else if (s->playerScale[i] <= 16)
            s->playerScale[i]++;
    }

    for (n = 3; n > 0; n--) {
        for (j = 0; j < n; j++) {
            int k0 = fn_02028210(j), k1 = fn_02028210(j + 1);
            if (k0 < k1 || (k0 == k1 && pw[j].y < pw[j + 1].y)) {
                PlayerWord t = pw[j];
                pw[j] = pw[j + 1];
                pw[j + 1] = t;
            }
        }
    }

    i = 0;
    a = next_used(ha, 0);
    b = next_used(hb, 0);
    while (i <= 3 || a <= 18 || b <= 18) {
        if (i <= 3) {
            int k = fn_02028210(i), c;
            int first = 1;

            if (a <= 18) {
                c = fn_0202816C(&ha[a]);
                if (k < c || (k == c && pw[i].y < ha[a].y))
                    first = 0;
            }
            if (first && b <= 18) {
                c = fn_0202816C(&hb[b]);
                if (k < c || (k == c && pw[i].y < hb[b].y))
                    first = 0;
            }
            if (first) {
                fn_02028630(i);
                i++;
                continue;
            }
        }
        if (a <= 18) {
            int takeA = 1;
            if (b <= 18) {
                int ca = fn_0202816C(&ha[a]), cb = fn_0202816C(&hb[b]);
                if (ca < cb || (ca == cb && ha[a].y < hb[b].y))
                    takeA = 0;
            }
            if (takeA) {
                fn_02028E7C(&ha[a]);
                a = next_used(ha, a + 1);
                continue;
            }
        }
        fn_02028E7C(&hb[b]);
        b = next_used(hb, b + 1);
    }
}
