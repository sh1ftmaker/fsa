#include "gba.h"
#include "gfx2.h"

/* A resumable Yaz0 decoder (the code bytes, literal bits MSB first, and back-references
 * of 2 bytes: length (b >> 12) + 2, or a third byte + 0x12 when that nibble is 0, distance
 * (b & 0xFFF) + 1, are Yaz0's). It decodes from gYazSrc_03005C4C while fewer than avail
 * input bytes have been read and stops before a token whose bytes have not all arrived, so
 * it can be called again as more of the file comes in. (The header is the caller's.) */
void fn_0202CCC4(int avail)
{
    while (gYazOut_03005C3C < gYazOutSize_03005C54) {
        if (gYazMask_03005C40 == 0) {
            if (gYazIn_03005C48 >= avail)
                return;
            gYazCode_03005C50 = gYazSrc_03005C4C[gYazIn_03005C48];
            gYazIn_03005C48++;
            gYazMask_03005C40 = 0x80;
        }
        if (gYazCode_03005C50 & gYazMask_03005C40) {
            /* a literal byte */
            int in = gYazIn_03005C48;

            if (in >= avail)
                return;
            gYazDst_03005C44[gYazOut_03005C3C] = gYazSrc_03005C4C[in];
            gYazIn_03005C48 = in + 1;
            gYazOut_03005C3C++;
        } else {
            int in = gYazIn_03005C48;
            const u8 *src;
            int b, back, n;

            if (in >= avail - 1)
                return;
            src = gYazSrc_03005C4C;
            b = (src[in] << 8) | src[in + 1];
            back = gYazOut_03005C3C - (b & 0xFFF) - 1;
            n = b >> 12;
            if (n == 0) {
                if (in >= avail - 2)
                    return;
                gYazIn_03005C48 = in + 2;
                n = src[in + 2] + 0x12;
                gYazIn_03005C48 = in + 3;
            } else {
                gYazIn_03005C48 = in + 2;
                n += 2;
            }
            for (; n > 0; n--) {
                gYazDst_03005C44[gYazOut_03005C3C] = gYazDst_03005C44[back];
                back++;
                gYazOut_03005C3C++;
            }
        }
        gYazMask_03005C40 >>= 1;
    }
}
