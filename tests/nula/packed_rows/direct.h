#ifndef NULA_DIRECT_ROW_H
#define NULA_DIRECT_ROW_H
#include "codec.h"
/* Use only when the palette was constant across the completed row.
 * Black border tags need an exact black entry; cursor/teletext fall back. */
int packed_row_direct(struct packed_row*,const uint32_t indices[80],const uint8_t tags[80],const uint16_t palette[16]);
#endif
