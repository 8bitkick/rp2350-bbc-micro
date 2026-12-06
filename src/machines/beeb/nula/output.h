#ifndef BEEB_NULA_OUTPUT_H
#define BEEB_NULA_OUTPUT_H
#include <stdint.h>
#include <stdbool.h>
struct render_struct;
void beeb_nula_output_init(struct render_struct*,const uint16_t* const* classic_rows,
                           void (*wait_scaler)(void));
int beeb_nula_request_output(struct render_struct*);
/* Core 1, after the ordinary renderer completes a scanline. */
bool beeb_nula_output_row(uint32_t row,uint32_t* pixels);
/* Core 0, stopped producer. false means the display was left untouched. */
bool beeb_nula_menu(bool active);
void beeb_nula_reset(void);
#endif
