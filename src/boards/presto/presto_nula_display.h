#ifndef PRESTO_NULA_DISPLAY_EXPERIMENT_H
#define PRESTO_NULA_DISPLAY_EXPERIMENT_H
#include <stdbool.h>
#include <stdint.h>
#if PRESTO_NULA_DISPLAY_EXPERIMENT
/* Owner-core, thread-context call only, after stopping rendering and serializing
 * every display-row publisher. The table has 480 aligned row pointers and a
 * NULL sentinel. RGB rows have 240 reversed-pin pixel words plus padding;
 * RGB row pointers must repeat the 256 source rows as floor(y*256/480).
 * classic rows have 60 packed words plus the existing end marker.
 * true acknowledges DMA ownership transfer: old rows may then be released.
 * false leaves the previous display untouched. This is not a replacement for
 * the asynchronous same-format board_display_set_rows API. */
/* Register while RGB scanout is stopped; reader returns 240 pin-order words. */
void board_display_nula_reader(int (*reader)(unsigned,void*));
uint32_t board_nula_cache_lock(void);
void board_nula_cache_unlock(uint32_t irq);
bool board_display_switch_nula(bool rgb565,const uint16_t* const* rows);
#endif
#endif
