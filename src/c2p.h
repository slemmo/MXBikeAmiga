/* Chunky to planar conversion for an 8-bitplane AGA screen. */
#ifndef C2P_H
#define C2P_H

#if defined(__m68k__) || defined(__mc68000__)
#define C2P_STORE(p, v) (*(unsigned long *)(p) = (v))
#else
#define C2P_STORE(p, v)                         \
    do {                                        \
        unsigned char *q_ = (p);                \
        q_[0] = (unsigned char)((v) >> 24);     \
        q_[1] = (unsigned char)((v) >> 16);     \
        q_[2] = (unsigned char)((v) >> 8);      \
        q_[3] = (unsigned char)(v);             \
    } while (0)
#endif

/* width must be a multiple of 32; planes[7] may be NULL for a 7-plane screen */
void c2p_8(const unsigned char *chunky, unsigned char *const planes[8], int bytes_per_row,
           int width, int height);

#endif
