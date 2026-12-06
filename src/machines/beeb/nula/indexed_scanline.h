#ifndef EXPERIMENT_NULA_SCANLINE_H
#define EXPERIMENT_NULA_SCANLINE_H
#include <stdint.h>
/* Experimental palette renderer: resolves each draw span at its current palette.
 * Input: eight physical colour indices per word, first pixel in low nibble.
 * Output: RGB565, keeping source pixels 0,1,2 of each four (640 -> 480).
 * Palette changes between words take effect without recolouring past pixels.
 * Requires a little-endian output consumer. Framebuffer consumer handles LCD pin order. */
struct nula_scanline {
 uint16_t palette[16];
 uint32_t pairs[256];
 uint32_t row[240];
 unsigned words;
};
void nula_begin_row(struct nula_scanline* s);
void nula_palette(struct nula_scanline* s, unsigned slot, uint16_t rgb444);
void nula_palette_batch(struct nula_scanline* s, const uint16_t rgb444[16]);
void nula_draw(struct nula_scanline* s, const uint32_t* indices, unsigned words);
void nula_draw_tagged(struct nula_scanline* s, const uint32_t* indices, const uint8_t* tags, unsigned words);
void nula_black(struct nula_scanline* s, unsigned words);
#endif
