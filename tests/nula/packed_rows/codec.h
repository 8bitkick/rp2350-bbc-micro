#ifndef NULA_PACKED_ROW_CODEC_H
#define NULA_PACKED_ROW_CODEC_H
#include <stdint.h>
/* Prototype only: 480 RGB565 pixels become 240 bytes of indices and <=16
 * palette entries. Failure requests the existing full RGB fallback. */
struct packed_row { uint32_t indices[60]; uint16_t palette[16]; unsigned colors; };
int packed_row_encode(struct packed_row*,const uint32_t rgb[240]);
void packed_row_decode(uint32_t rgb[240],const struct packed_row*);
#endif
