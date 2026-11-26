#include "client.h"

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
