/* The client program's shared state (core: link, records, main loop). Subsystems have
 * their own headers (sound.h, gfx1.h, gfx2.h); what more than one of them uses is here.
 * Addresses: ram_core.ld. */
#ifndef CLIENT_H
#define CLIENT_H
#include "gba.h"

/* ---- the GBA header the BIOS's JOY boot leaves in EWRAM (the multiboot image's own) ---- */
#define BOOT_GAME_CODE  (*(vu32 *)0x020000AC)   /* patched by the GameCube: "G4SE" */
#define BOOT_MODE       (*(vu8 *)0x020000C4)    /* 1 = booted over the JOY bus */
#define BOOT_PORT       (*(vu8 *)0x020000C5)    /* the GameCube port (slave id) */
#define BOOT_TICK       (*(vu32 *)0x020000C8)   /* the GameCube's boot tick (OSGetTick) */
#define CART_GAME_CODE  (*(vu32 *)0x080000AC)   /* a cartridge's header, if one is inserted */
#define CART_FIXED_96   (*(vu8 *)0x080000B2)
#define CART_FIXED_96H  (*(vu16 *)0x080000B2)

/* ---- the record the GameCube sends every frame ----
 * The GameCube builds it with MWCC's MSB-first bitfields (cls_804AA858Sub11C, game/Map.h)
 * and sends it byte for byte; the GBA reads each 4-byte transfer little-endian, so with
 * GCC's LSB-first bitfields the fields below are the GameCube's, in reverse order per byte. */
enum RecordKind {
    REC_VIEW = 5,           /* the regular view: marks, scroll, sprite words, layer mask */
    REC_FILE_HEADER = 6,    /* a file: compressed flag (byte 8), destination (word 3) */
    REC_FILE_DATA = 7,      /* n - 2 words of the file */
    REC_FILE_END = 8,       /* the last data words; the GBA acknowledges with ACK_FILE */
    REC_IDLE = 9,           /* nothing to show (menus) */
    REC_MSG_START = 10,     /* a message's characters, 16-bit codes */
    REC_MSG_DATA = 11,
    REC_MSG_END = 12,       /* acknowledged with ACK_MSG */
    REC_NONE = 13,          /* nothing to show (in game: cutscenes, loading) */
    REC_VIEW_OTHER = 14,    /* a view for a GBA whose player is not taking part */
};

typedef struct RecordHead {     /* word 0 */
    u32 checksum : 8;           /* sum of the bytes from 8 to the end */
    u32 links : 4;              /* field_0x1_0: lbl_8053ACF8[0..3] */
    u32 setMask : 4;            /* mMask: which marks belong to players on the overworld */
    u32 player : 2;             /* mPlayer: this GBA's (representative) player */
    u32 valid : 3;              /* mValid: the player's layer - 7 in a sub-area, else 0 */
    u32 field_0x2_5 : 1;
    u32 phase : 2;              /* mMode: lbl_80506D48, +1 every record; word 1's layout, and
                                 * the sequence number of file and message records */
    u32 sizeSel : 2;            /* field_0x3_0: words in the record, gRecordWords_0202F3F0 */
    u32 effect : 2;             /* field_0x3_2: lbl_8053ACE8 (a screen effect) */
    u32 kind : 4;               /* enum RecordKind */
} RecordHead;

/* word 1, by phase (fillRecordHeader_803085A4) */
typedef struct RecordStatusEven {   /* phases 0 and 2 */
    u32 sound : 5;              /* field_0x4_0: lbl_80506D38 (all phases) */
    u32 maxLife : 3;            /* heart containers / 4 - 1 */
    u32 life : 7;               /* quarter hearts */
    u32 flag15 : 1;             /* field_0x5_7 */
    u32 choice : 2;             /* fn_8037EE8C */
    u32 counter : 14;           /* lbl_80529DEC.field_0xe8 + 5000 (0-14999) */
} RecordStatusEven;
typedef struct RecordStatus1 {      /* phase 1 */
    u32 sound : 5;
    u32 flags : 2;              /* count | busy << 1 | timed (-> State_030014F0.field_0x47_0) */
    u32 : 1;
    u32 : 4;
    u32 item : 4;               /* field_0x5_4: 15 = none (-> State_030014F0.field_0x34) */
    u32 : 16;
} RecordStatus1;
typedef struct RecordStatusOdd {    /* phase 3; the last two bytes also in phase 1 views */
    u32 sound : 5;
    u32 bits5 : 2;              /* field_0x4_5: layer bits 12-13 */
    u32 timerLo : 1;            /* a timer in s: timerHi << 1 | timerLo */
    u32 timerHi : 4;
    u32 offsetMode : 2;         /* mOffsetMode */
    u32 bit14 : 1;              /* field_0x5_6 */
    u32 bit15 : 1;              /* field_0x5_7 */
    u32 states : 8;             /* fn_80306A94: 2 bits a player */
    u32 blend : 4;              /* field_0x7_0: a bit a player (fn_8023BCD4 < 0xA0) */
    u32 squash : 4;             /* field_0x7_4: a bit a player (fn_8022BECC) */
} RecordStatusOdd;

/* a player mark (words 2-5 of a view) and a sprite word (words 6..n-2) */
typedef struct RecordMark {
    u32 idLo : 8;
    u32 y : 8;
    u32 x : 9;                  /* 0x180 (with y 0xE0) = hidden */
    u32 idHi : 2;
    u32 scrollBit : 1;          /* see Record_030046C0.scrollX */
    u32 scroll : 4;
} RecordMark;
typedef struct RecordSprite {
    u32 idLo : 8;
    u32 y : 8;
    u32 x : 9;
    u32 idHi : 2;
    u32 spin : 1;               /* field_0x3_3 */
    u32 scale2x : 1;            /* field_0x3_4 */
    u32 kind : 3;
} RecordSprite;

typedef union RecordWord {
    u32 raw;
    u8 bytes[4];
    u16 halves[2];
    RecordHead head;
    RecordStatusEven even;
    RecordStatus1 phase1;
    RecordStatusOdd odd;
    RecordMark mark;
    RecordSprite sprite;
} RecordWord;
#define RECORD_MAX_WORDS 26

/* ---- the link state (fn_02025A8C ..): 0x03005A40, 0x64 bytes, shared with the serial IRQ ---- */
enum LinkStep {             /* handshake (connected == 0) */
    LINK_IDLE = 0,
    LINK_RESET = 1,         /* JOY reset seen: the game code is in JOY_TRANS */
    LINK_GAME_CODE = 2,     /* the GameCube read it; waiting for the disc id */
    LINK_DISC_ID = 3,       /* waiting for 4 ("send your packet") */
    LINK_PACKET = 4,        /* sending the 32-byte packet */
    LINK_TICK = 5,          /* waiting for the tick word */
    LINK_TICK_ECHO = 6,     /* echoing it */
};
enum LinkRx {               /* connected */
    RX_IDLE = 0,            /* expecting word 0 of a record (or 2: new packet) */
    RX_KEYS = 1,            /* the key word is in JOY_TRANS */
    RX_PACKET = 2,          /* receiving (then sending back) a new 32-byte packet */
    RX_RECORD = 5,          /* receiving a record's words */
};
struct Link_03005A40 {
    u8 connected;           /* 0x00 */
    u8 step;                /* 0x01 enum LinkStep */
    u8 idleFrames;          /* 0x02 V-blanks since the last serial IRQ (fn_02025F0C) */
    u8 timedOut;            /* 0x03 set after 11 of them: the main loop resets the link */
    u8 rx;                  /* 0x04 enum LinkRx */
    u8 pos;                 /* 0x05 word index of a record, byte offset into the packets */
    u8 keepRcnt;            /* 0x06 fn_02025DB0 skips RCNT = 0x8000 once (init) */
    u8 resets;              /* 0x07 JOY resets in a row: 30 -> fn_0202F078 */
    u8 irqsSinceReset;      /* 0x08 */
    u8 recordWords;         /* 0x09 of the record being received */
    u8 field_0x0a[2];
    u32 gameCode;           /* 0x0C sent after a JOY reset */
    u32 discIdRecv;         /* 0x10 */
    u32 discId;             /* 0x14 expected */
    union {                 /* 0x18: the session packet, then the new one the GameCube sent */
        u32 words[16];
        u8 bytes[64];
    } packet;               /* bytes: 0 boot mode, 1 port, 2 cartridge 0xB2, 3 1 = JOY boot,
                             * words: 1 boot tick, 2 echoed tick, 3 cartridge game code */
    RecordWord *recv;       /* 0x58 the record being received */
    RecordWord *ready;      /* 0x5C the last complete one */
    RecordWord *record;     /* 0x60 the one the main loop works on */
};
extern volatile struct Link_03005A40 gLink_03005A40;
extern RecordWord gRecordBufs_03005830[RECORD_MAX_WORDS];   /* the three buffers (init) */
extern RecordWord gRecordBufs_030059D0[RECORD_MAX_WORDS];
extern RecordWord gRecordBufs_03005AB0[RECORD_MAX_WORDS];
extern vu32 gRecordPending_03005AA4;    /* 1: a record is complete and not yet taken */
extern vu8 gRecordReady_03002F20;       /* 1: a record is complete (the main loop waits for it) */
extern vu32 gKeyWord_03004D00;          /* sent when a record is complete */
extern vu8 gUnk_0300589C;               /* cleared by the serial IRQ (FIXME: read by nobody?) */

/* the key word (GBA order): byte 0 the acknowledgement, bytes 1-2 the keys (bit 15 from
 * State_030014F0.field_0x4a_0), byte 3 fn_02025A1C's CRC of bytes 1-2 */
#define ACK_NONE 1
#define ACK_FILE 2
#define ACK_MSG  3
extern u8 gKeyAck_03002F24;

/* ---- what the record parser keeps: 0x030046C0 ---- */
/* A player's mark as the parser stores it (gfx1: PlayerWord). */
typedef struct PlayerWord {
    u32 y : 8;
    u32 x : 9;
    u32 frame : 10;             /* player_sob frame id */
    u32 squash : 1;             /* bit 27: affine matrices 20-23 (half height) */
    u32 player : 2;             /* bits 28-29 */
    u32 layer : 2;              /* bits 30-31: the sort key (fn_02028210) */
    u32 blend : 1;              /* word 1 bit 0: semi-transparent */
    u32 pad : 31;
} PlayerWord;

/* One sprite of the record's sprite table (38 entries at 0x030058A0: two halves of 19, by
 * the record phase's bit 0). x == SPRITE_X_UNUSED marks a free entry. */
#define SPRITE_X_UNUSED 0x180
typedef struct SpriteWord {
    u32 y : 8;
    u32 x : 9;
    u32 frame : 10;             /* SOB frame id */
    u32 kind : 3;               /* 0-1 enemy_both2_sob, 2 enemy_both_sob, 3-7 player_sob */
    u32 scale2x : 1;            /* bit 30 */
    u32 modeLo : 1;             /* mode bit 0 (bit 31): 1 = spin */
    u32 modeHi : 1;             /* mode bit 1 (word 1 bit 0): 2 = vertical mirror */
    u32 pad : 31;
} SpriteWord;
#define SPRITE_MODE(w) ((w)->modeLo | ((w)->modeHi << 1))
#define SPRITES_PER_HALF 19
extern SpriteWord gSprites_030058A0[2 * SPRITES_PER_HALF];

struct Record_030046C0 {
    PlayerWord players[4];      /* 0x00 the four marks */
    u32 dataBytes;              /* 0x20 (words - 2) * 4: the payload */
    u16 scrollX;                /* 0x24 9-bit, from marks 0 and 1 (also a timer, see 0x24 of
                                 * State_030014F0) */
    u16 scrollY;                /* 0x26 from marks 2 and 3 */
    u8 words;                   /* 0x28 */
    u8 kind;                    /* 0x29 enum RecordKind */
    u8 phase;                   /* 0x2A */
    u8 sizeSel;                 /* 0x2B */
    u8 selfPlayer;              /* 0x2C compared with PlayerWord.player (fn_02028210) */
    u8 valid;                   /* 0x2D 1 = the checksum matched */
    u8 overlay;                 /* 0x2E mark 3's scroll bit: the overlay grid is shown */
    u8 states;                  /* 0x2F phases 1/3: 2 bits a player (-> PlayerWord.layer) */
    u8 field_0x30;              /* phases 1/3: low nibble squash bits, high nibble blend bits */
    u8 effect;                  /* 0x31 RecordHead.effect */
    u8 offsetMode;              /* 0x32 phase 3 (-> State_030014F0.waveMode) */
    u8 field_0x33;              /* 0x33 phase 3 bits 5-6 */
};
extern struct Record_030046C0 gRecord_030046C0;

/* ---- state shared by the main loop, the V-blank handler and the drawing: 0x030014F0 ---- */
struct State_030014F0 {
    u16 dispcnt;                /* 0x00 -> REG_DISPCNT in the V-blank handler (fn_02027AA4) */
    u16 mosaic;                 /* 0x02 -> REG_MOSAIC */
    u16 bldcnt;                 /* 0x04 -> REG_BLDCNT */
    u16 bldy;                   /* 0x06 -> REG_BLDY */
    u16 field_0x08;             /* 0x08 this GBA's player mark: x */
    u16 field_0x0a;             /* 0x0A y */
    struct { u16 x, y; } bgScroll[2]; /* 0x0C, 0x10: BG2/BG3 scroll, double-buffered by bufSel */
    u8 field_0x14[8];
    u16 bg1hofs;                /* 0x1C -> REG_BG1HOFS */
    u16 field_0x1e;             /* backdrop colour of BG palette buffer 0x03004D10 */
    u16 field_0x20;             /* backdrop colour of BG palette buffer 0x03001540 */
    s16 field_0x22;             /* phases 0/2: the counter - 5000 (rupees / force gems) */
    u16 field_0x24;             /* phases 1/3: the timer (> 20: - 20) */
    u16 field_0x26;             /* where the timer is drawn; 0x1E = not drawn */
    u16 wavePhase;              /* 0x28: 8.8 phase of the per-line BG scroll wave */
    u16 waveAmp;                /* 0x2A */
    u8 bldEva;                  /* 0x2C -> REG_BLDALPHA low byte */
    u8 bldEvb;                  /* 0x2D -> REG_BLDALPHA high byte */
    s8 oamCount;                /* 0x2E: next free OAM shadow entry; < 0 = full */
    u8 field_0x2f;
    u8 tileSlotCount[2];        /* 0x30 (bufSel set), 0x31 (clear) */
    u8 layer;                   /* 0x32 RecordHead.valid (0xFF at init) */
    u8 prevLayer;               /* 0x33 the layer of the last view (0xFF at init) */
    u8 field_0x34;              /* phase 1: the item box's icon (0xF = none) */
    u8 life;                    /* 0x35 quarter hearts */
    u8 field_0x36;
    u8 maxLife;                 /* 0x37 heart containers x 4 */
    u8 choice;                  /* 0x38 the message choice cursor (fn_8037EE8C) */
    u8 soundRequest;            /* 0x39 the largest RecordStatus*.sound since played */
    u8 spinAngle;               /* 0x3A: +0x20 a frame in V-blank */
    u8 bgAnimTimer;             /* 0x3B */
    u8 field_0x3c;              /* screen-effect kind (1-4), see fn_02027624 */
    u8 field_0x3d;              /* screen-effect counter */
    u8 playerScale[4];          /* 0x3E */
    u8 linkBits[4];             /* 0x42 RecordHead.links, a byte each (gfx1: playerScale counts up) */
    /* 0x46 */
    u8 setMask : 4;             /* RecordHead.setMask */
    u8 waveMode : 3;
    u8 waveOn : 1;
    /* 0x47 */
    u8 field_0x47_0 : 2;        /* phase 1 bits 5-6 */
    u8 field_0x47_2 : 2;        /* Record_030046C0.field_0x33 at a view */
    u8 effectState : 2;         /* 1 = running a gEffectHandlers_0202FCF4 handler, 2 = undoing, 3 = done */
    u8 bufSel : 1;
    u8 filesPending : 1;        /* set at init, cleared by the end-of-files file (0xFFFFFFFF) */
    /* 0x48 */
    u8 frameDone : 1;           /* the main loop finished a record; V-blank takes it */
    u8 field_0x48_1 : 1;        /* RecordHead.field_0x2_5 */
    u8 field_0x48_2 : 1;        /* phase 3 bit 15 */
    u8 bgMapsDirty : 1;         /* V-blank copies 0x02031000 / 0x0203E000 to VRAM */
    u8 palDirty : 1;            /* V-blank copies a palette pair */
    u8 field_0x48_5 : 1;
    u8 field_0x48_6 : 1;        /* the timer is drawn in the HUD */
    u8 field_0x48_7 : 1;        /* phase 2 bit 15 */
    /* 0x49 */
    u8 waveBuf : 1;
    u8 bgAnimOn : 1;
    u8 bgAnimFrame : 2;
    u8 field_0x49_4 : 1;        /* phase 3 bit 14 */
    u8 field_0x49_5 : 1;
    u8 msgOpen : 1;             /* 0x49 bit 6: a message is open (acknowledged) */
    u8 field_0x49_7 : 1;
    /* 0x4A */
    u8 keyBit15 : 1;            /* -> the key word's bit 15 (the GameCube's field_0xe6) */
    u8 field_0x4a_1 : 7;
};
extern struct State_030014F0 gState_030014F0;

/* ---- files (records 6-8) ---- */
#define FILE_DEST_NONE      0xFFFFFFFF  /* end of the boot set */
#define FILE_DEST_RESET     0xAAAAAAAA  /* start of the boot set */
#define FILE_DEST_BGPAL_A   0x05000001
#define FILE_DEST_BGPAL_B   0x05000002
#define FILE_DEST_OBJPAL_A  0x05000201
#define FILE_DEST_OBJPAL_B  0x05000202
#define FILE_DEST_GRID0     0x0600C000
#define FILE_DEST_GRID1     0x0600E000
#define FILE_DEST_BGCHARS   0x06000000
extern u32 gFileDest_030014B0;
extern u8 gFileMode_030044A0;           /* 0 raw, 1 Yaz0 (start), 2 Yaz0 (running) */
extern u32 gFileSize_03001214;          /* bytes received so far */
extern u8 *gFileWrite_03002F28;         /* where the next bytes go (from 0x02000200) */
#define gFileBuf_02000200 ((u8 *)0x02000200)
extern u8 gFileSeq_03005824;            /* phase of the last file / message record; 0xFF none */

/* ---- messages (records 10-12) ---- */
#define MSG_TEXT_LEN 128
extern u16 gMsgText_030025A0[MSG_TEXT_LEN];     /* the codes; 0xFFFF starts a message */
extern u8 gMsgLen_03005898;             /* codes in it; 0x80 = full */
extern u8 gMsgEnable_03002560;          /* mark 1's scroll bit: a message window is up */

/* ---- the rest ---- */
extern u16 gKeys_03001740;              /* held (KEYINPUT inverted) */
extern u16 gKeysNew_03002564;           /* pressed since the last frame */
extern u8 gPort_03001210;               /* BOOT_PORT */
extern u32 gGimmickFlags_03003898;      /* the layer mask word, even phases */
extern u32 gGimmickFlags_03001424;      /* odd phases */
extern u8 gUnk_030046B0;                /* an overlay view was shown (fn_02028140 at the end) */
extern u8 gUnk_03005820;                /* phase 0 bit 15 */
extern u32 gUnk_03001F50;
extern u32 gUnk_03005710;
extern u32 gUnk_03002570[10];
extern u32 gUnk_03003870[10];
extern u16 gHudMap_03003CA0[0x400];
extern void (*gIrqTable_030014C0[9])(void);
extern u32 gIntrMainCopy_03002F30[0x50];

/* read-only tables in the image */
extern const u8 gRecordWords_0202F3F0[4];        /* 26, 24, 16, 12 */
extern const u32 gDiscId_0202F3F4;               /* "G4SE" */
extern const u32 gGameCode_0202FCC8;             /* "G4SE" */
extern void (*const gIrqTable_0202FD00[9])(void);
extern void (*const gEffectHandlers_0202FCF4[3])(void);

/* ---- functions ---- */
/* SDK code kept as it is (main.c) */
void crt0_start(void);
void intr_main(void);
void AgbMain(void);
/* link.c */
u32 fn_02025A1C(u32 data);
int fn_02025A8C(u32 word);
int fn_02025C20(void);
void fn_02025CCC(void);
void fn_02025CFC(void);
void fn_02025DB0(void);
void fn_02025E34(void);
int fn_02025F0C(void);
void fn_02025F34(void);
/* main.c */
int fn_02025F78(void);
void fn_020264C0(void);
void fn_020264F8(void);
void fn_020265A4(void);
void fn_02026890(void);
void fn_02026D40(void);
void fn_020276A8(void);
void fn_02027760(void);
void fn_02027830(void);
void fn_02027AA4(void);
void fn_02027DDC(void);
void fn_0202F078(void);
#endif
