#include "gba.h"

/* Clears n bytes, one byte at a time (called by the sound driver's note-on, fn_0202D9C0).
 * The original is compiled C next to the libgcc helpers; the C library's name for it is not
 * known, so it keeps its address name. The libgcc helpers (__divsi3 and friends,
 * _call_via_rN), memcpy (newlib), the SWI wrappers, crt0 and intr_main are not written in C:
 * the toolchain's libgcc and the SDK code in the image stand for them. */
void fn_0202F374(void *dst, u32 n)
{
    u8 *p = dst;

    while (n-- != 0)
        *p++ = 0;
}
