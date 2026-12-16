/* Engine sound loops rendered by tools/engine_sound (see engine_data.c). */
#ifndef ENGINE_DATA_H
#define ENGINE_DATA_H

extern const float engine_idle, engine_redline;
extern const int engine_loops;
extern const float engine_rpm[];    /* rpm each loop was rendered at */
extern const float engine_period[]; /* Paula period that plays it at that rpm */
extern const unsigned long engine_len[];  /* samples per loop (even) */
extern const unsigned long engine_on[];   /* offset of the on-throttle loop */
extern const unsigned long engine_off[];  /* offset of the off-throttle loop */
extern const unsigned long engine_data_size;
extern const signed char engine_data[];

#endif
