#ifndef NULA_TRIPLE_ROW_H
#define NULA_TRIPLE_ROW_H
#include <stdint.h>
/* Exact 480-pixel row represented as 160 tripled palette indices. */
struct triple_row {uint32_t indices[20];uint16_t palette[16];};
int triple_row_encode(struct triple_row*,const uint32_t indices[80],const uint8_t tags[80],const uint16_t palette[16]);
void triple_row_decode(void* output,const struct triple_row*);
#endif
