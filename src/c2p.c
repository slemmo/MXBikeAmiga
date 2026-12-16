/* Chunky to planar: converts the 8-bit chunky buffer (one palette index per
 * pixel) into 8 Amiga bitplanes, 32 pixels at a time, with the classic
 * merge (bit-matrix transpose) method. */
#include "c2p.h"

#if defined(__m68k__) || defined(__mc68000__)
#define LOAD32(p) (*(const unsigned long *)(p))
#else
static unsigned long load_be(const unsigned char *p)
{
    return ((unsigned long)p[0] << 24) | ((unsigned long)p[1] << 16) |
           ((unsigned long)p[2] << 8) | (unsigned long)p[3];
}
#define LOAD32(p) load_be(p)
#endif

/* swap the bits of a selected by (m << s) with the bits of b selected by m */
#define MERGE(a, b, s, m)                     \
    do {                                      \
        unsigned long t_ = (((a) >> (s)) ^ (b)) & (m); \
        (b) ^= t_;                            \
        (a) ^= t_ << (s);                     \
    } while (0)

void c2p_8(const unsigned char *chunky, unsigned char *const planes[8], int bytes_per_row,
           int width, int height)
{
    int y, x;
    for (y = 0; y < height; y++) {
        const unsigned char *src = chunky + y * width;
        unsigned long off = (unsigned long)y * (unsigned long)bytes_per_row;
        for (x = 0; x < width; x += 32, src += 32, off += 4) {
            unsigned long a0 = LOAD32(src), a1 = LOAD32(src + 4);
            unsigned long a2 = LOAD32(src + 8), a3 = LOAD32(src + 12);
            unsigned long a4 = LOAD32(src + 16), a5 = LOAD32(src + 20);
            unsigned long a6 = LOAD32(src + 24), a7 = LOAD32(src + 28);

            /* five swaps of a word-index bit with a bit position, each
             * complementing, take (word, bit) = (pixel/4, pixel%4 and plane)
             * to (plane, 31 - pixel) */
            MERGE(a4, a0, 16, 0x0000ffffUL);
            MERGE(a5, a1, 16, 0x0000ffffUL);
            MERGE(a6, a2, 16, 0x0000ffffUL);
            MERGE(a7, a3, 16, 0x0000ffffUL);

            MERGE(a2, a0, 8, 0x00ff00ffUL);
            MERGE(a3, a1, 8, 0x00ff00ffUL);
            MERGE(a6, a4, 8, 0x00ff00ffUL);
            MERGE(a7, a5, 8, 0x00ff00ffUL);

            MERGE(a1, a0, 4, 0x0f0f0f0fUL);
            MERGE(a3, a2, 4, 0x0f0f0f0fUL);
            MERGE(a5, a4, 4, 0x0f0f0f0fUL);
            MERGE(a7, a6, 4, 0x0f0f0f0fUL);

            MERGE(a4, a0, 2, 0x33333333UL);
            MERGE(a5, a1, 2, 0x33333333UL);
            MERGE(a6, a2, 2, 0x33333333UL);
            MERGE(a7, a3, 2, 0x33333333UL);

            MERGE(a2, a0, 1, 0x55555555UL);
            MERGE(a3, a1, 1, 0x55555555UL);
            MERGE(a6, a4, 1, 0x55555555UL);
            MERGE(a7, a5, 1, 0x55555555UL);

            if (planes[7]) /* the 8th plane is skipped on a 7-plane screen */
                C2P_STORE(planes[7] + off, a0);
            C2P_STORE(planes[3] + off, a1);
            C2P_STORE(planes[6] + off, a2);
            C2P_STORE(planes[2] + off, a3);
            C2P_STORE(planes[5] + off, a4);
            C2P_STORE(planes[1] + off, a5);
            C2P_STORE(planes[4] + off, a6);
            C2P_STORE(planes[0] + off, a7);
        }
    }
}
