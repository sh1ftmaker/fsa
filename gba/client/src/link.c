/* The JOY-bus link: the boot handshake, the per-frame record and the key word.
 * The GameCube side is the game's client thread (fn_80300E1C, tu_803006E8.cpp) and the
 * packet callback fn_80300A8C. Everything here runs in the serial IRQ except
 * fn_02025DB0 / fn_02025E34 / fn_02025F34 (main loop, with the IRQ masked) and
 * fn_02025F0C (V-blank). */
#include "client.h"

#define LINK gLink_03005A40

/* The key word's check byte (the GameCube recomputes it: fn_803006E8): a CRC-8 with
 * polynomial 0xCD over the low 16 bits, LSB byte first, each byte MSB first, then
 * flushed with eight zero bits. */
u32 fn_02025A1C(u32 data)
{
    u32 crc = 0;
    int i;
    u32 bit;

    for (i = 0; i < 2; i++) {
        for (bit = 0x80; bit != 0; bit >>= 1) {
            crc <<= 1;
            if (data & bit)
                crc |= 1;
            if (crc & 0x100)
                crc ^= 0xCD;
        }
        data >>= 8;
    }
    for (i = 0; i < 8; i++) {
        crc <<= 1;
        if (crc & 0x100)
            crc ^= 0xCD;
    }
    return crc & 0xFF;
}

/* A word arrived (JOY_RECV). Returns 0 when it does not fit the protocol state, which
 * makes the IRQ handler drop the connection. */
int fn_02025A8C(u32 word)
{
    RecordWord *buf;
    u32 kind;

    if (!LINK.connected) {
        if (LINK.step == LINK_GAME_CODE) {
            if (word != LINK.discId)
                return 0;
            REG_JOYSTAT = JOYSTAT_PSF0 | JOYSTAT_PSF1;
            LINK.discIdRecv = word;
            LINK.step = LINK_DISC_ID;
            return 1;
        }
        if (LINK.step == LINK_DISC_ID) {
            if (word != 4)
                return 0;
            /* the packet goes out word by word as the GameCube reads it (fn_02025C20) */
            REG_JOY_TRANS = LINK.packet.words[0];
            LINK.step = LINK_PACKET;
            LINK.pos = 4;
            return 1;
        }
        if (LINK.step == LINK_TICK) {
            REG_JOY_TRANS = word;
            LINK.packet.words[2] = word;
            LINK.step = LINK_TICK_ECHO;
            return 1;
        }
        return 0;
    }

    switch (LINK.rx) {
    case RX_IDLE:
        LINK.pos = 0;
        if (word == 2) {                /* the GameCube sends a new packet (its message 5) */
            LINK.rx = RX_PACKET;
            return 1;
        }
        if (word == 3)                  /* message 4: FIXME, refused here */
            return 0;
        if (BOOT_MODE == 0 && LINK.packet.bytes[3] == 0)
            return 0;
        kind = word >> 28;
        if (kind - 1 > 13)              /* kinds 0 and 15 */
            return 0;
        if (kind <= 4)                  /* FIXME: kinds 1-4 are taken and ignored */
            return 1;
        LINK.recordWords = gRecordWords_0202F3F0[(word >> 24) & 3];
        /* fall through: word 0 of a record */
    case RX_RECORD:
    case 7:                             /* FIXME: 7 and 11 are never set */
    case 11:
        LINK.rx = RX_RECORD;
        buf = LINK.recv;
        buf[LINK.pos].raw = word;
        LINK.pos++;
        if (LINK.pos == LINK.recordWords) {
            LINK.rx = RX_KEYS;
            REG_JOY_TRANS = gKeyWord_03004D00;
            LINK.recv = LINK.ready;
            LINK.ready = buf;
            gRecordPending_03005AA4 = 1;
            gRecordReady_03002F20 = 1;
        }
        return 1;
    case RX_PACKET:
        if (LINK.pos > 0x1F)
            return 0;
        LINK.packet.words[8 + LINK.pos / 4] = word;
        LINK.pos += 4;
        if (LINK.pos == 0x20) {
            /* keep the fields the GBA owns, then send the new packet back from word 0 */
            LINK.packet.bytes[0x22] = LINK.packet.bytes[2];
            LINK.packet.words[11] = LINK.packet.words[3];
            REG_JOY_TRANS = LINK.packet.words[8];
            LINK.pos += 4;
        }
        return 1;
    default:
        return 0;
    }
}

/* The GameCube read the word in JOY_TRANS. Returns 0 when that was not expected. */
int fn_02025C20(void)
{
    if (!LINK.connected) {
        if (LINK.step == LINK_RESET) {
            LINK.step = LINK_GAME_CODE;
            return 1;
        }
        if (LINK.step == LINK_PACKET) {
            if (LINK.pos != 0x20)
                goto send_packet;
            if (LINK.packet.bytes[3]) {
                LINK.step = LINK_TICK;
                return 1;
            }
            goto connect;
        }
        if (LINK.step == LINK_TICK_ECHO)
            goto connect;
        return 0;
connect:
        LINK.connected = 1;
        LINK.rx = RX_IDLE;
        LINK.step = LINK_IDLE;
        return 1;
    }

    if (LINK.rx == RX_KEYS) {
        LINK.rx = RX_IDLE;
        return 1;
    }
    if (LINK.rx != RX_PACKET)
        return 0;
    if (LINK.pos < 0x20)
        return 0;
    if (LINK.pos == 0x40) {
        u32 i;
        for (i = 0; i < 0x20; i += 4)
            LINK.packet.words[i / 4] = LINK.packet.words[8 + i / 4];
        LINK.rx = RX_IDLE;
        return 1;
    }
send_packet:
    REG_JOY_TRANS = LINK.packet.words[LINK.pos / 4];
    LINK.pos += 4;
    return 1;
}

/* JOY reset (the GameCube's GBAReset): answer with the game code, status PSF1. */
void fn_02025CCC(void)
{
    (void)REG_JOY_RECV;
    REG_JOY_TRANS = LINK.gameCode;
    REG_JOYSTAT = JOYSTAT_PSF1;
    LINK.connected = 0;
    LINK.step = LINK_RESET;
    LINK.rx = RX_IDLE;
}

/* The serial IRQ handler (gIrqTable_0202FD00[0]). */
void fn_02025CFC(void)
{
    u16 cnt = REG_JOYCNT;

    if ((cnt & JOYCNT_SEND) && !fn_02025C20())
        goto drop;
    if ((cnt & JOYCNT_RECV) && !fn_02025A8C(REG_JOY_RECV))
        goto drop;
    goto done;
drop:
    REG_JOYSTAT = 0;
    LINK.connected = 0;
    LINK.step = LINK_IDLE;
done:
    if (cnt & JOYCNT_RESET) {
        fn_02025CCC();
        /* resets with fewer than three other IRQs in between: after 30 of them, with no
         * cartridge, the GBA resets itself */
        if (LINK.irqsSinceReset <= 2) {
            if (++LINK.resets > 29)
                fn_0202F078();
        }
        LINK.irqsSinceReset = 0;
    } else if (LINK.irqsSinceReset > 1) {
        LINK.resets = 0;
    } else {
        LINK.irqsSinceReset++;
    }
    REG_JOYCNT = cnt;               /* acknowledge the flags that were set */
    gUnk_0300589C = 0;
    LINK.idleFrames = 0;
}

/* Reset the JOY port and the link state (also when the main loop gives up on a link). */
void fn_02025DB0(void)
{
    u16 ime = REG_IME;

    REG_IME = 0;
    if (LINK.keepRcnt == 0)
        REG_RCNT = 0x8000;
    REG_RCNT = 0xC000;              /* JOY bus mode */
    REG_JOYSTAT = 0;
    (void)REG_JOY_RECV;
    REG_JOY_TRANS = 0;
    REG_JOYCNT = JOYCNT_RESET | JOYCNT_RECV | JOYCNT_SEND | JOYCNT_IRQ;
    REG_IF = INTR_SIO;
    LINK.idleFrames = 0;
    LINK.timedOut = 0;
    LINK.connected = 0;
    LINK.step = LINK_IDLE;
    LINK.keepRcnt = 0;
    LINK.resets = 0;
    LINK.irqsSinceReset = 0;
    gRecordReady_03002F20 = 0;
    gKeyWord_03004D00 = 1;
    REG_IME = ime;
}

/* Init: the link state, the session packet (from the boot header when JOY-booted, else
 * from a cartridge), the record buffers; enables the serial IRQ. */
void fn_02025E34(void)
{
    u16 ime = REG_IME;
    u32 i;
    u8 mode;

    REG_IME = 0;
    for (i = 0; i < sizeof(struct Link_03005A40); i++)
        ((volatile u8 *)&LINK)[i] = 0;
    LINK.keepRcnt = 1;
    fn_02025DB0();
    REG_IE |= INTR_SIO;
    mode = BOOT_MODE;
    if (mode != 0) {
        LINK.gameCode = BOOT_GAME_CODE;
        LINK.discId = LINK.gameCode;
        LINK.packet.bytes[0] = mode;
        LINK.packet.bytes[1] = BOOT_PORT;
        LINK.packet.bytes[3] = 1;
        LINK.packet.words[1] = BOOT_TICK;
    } else {
        LINK.gameCode = CART_GAME_CODE;
        LINK.discId = gDiscId_0202F3F4;
    }
    LINK.packet.bytes[2] = CART_FIXED_96H;
    LINK.packet.words[3] = CART_GAME_CODE;
    gKeyWord_03004D00 = 1;
    LINK.recordWords = 26;
    LINK.recv = gRecordBufs_03005AB0;
    LINK.ready = gRecordBufs_030059D0;
    LINK.record = gRecordBufs_03005830;
    gRecordPending_03005AA4 = 0;
    REG_IME = ime;
}

/* V-blank: count frames without a serial IRQ; returns 1 (and flags it) after 11. */
int fn_02025F0C(void)
{
    if (LINK.idleFrames > 10) {
        LINK.timedOut = 1;
        return 1;
    }
    LINK.idleFrames++;
    return 0;
}

/* Take the complete record: it becomes the one the main loop works on. */
void fn_02025F34(void)
{
    RecordWord *t;

    REG_IME = 0;
    REG_IE &= ~INTR_SIO;
    REG_IME = 1;
    t = LINK.ready;
    LINK.ready = LINK.record;
    LINK.record = t;
    gRecordPending_03005AA4 = 0;
    REG_IE |= INTR_SIO;
}
