#ifndef NULA_FRAMEBUFFER_EXPERIMENT_H
#define NULA_FRAMEBUFFER_EXPERIMENT_H
#include <stdint.h>
#include <stddef.h>
#include "triple.h"
enum { NULA_FB_ROWS=256, NULA_FB_WORDS=241, NULA_LCD_ROWS=480 };
/* Host-tested allocation/lifetime prototype. Caller serializes all access.
 * switch_display must synchronously quiesce/reconfigure the complete DMA/PIO
 * graph and acknowledge ownership transfer. A queued pointer swap is NOT
 * sufficient. On false it must leave the previous display untouched. */
struct nula_fb_ops {
 void* ctx;
 void* (*try_psram)(void*,size_t);
 int (*reclaim_clean)(void*); /* true only if memory was actually reclaimed */
 void (*free_psram)(void*,void*);
 int (*switch_display)(void*,int rgb565,const uint16_t* const* rows);
 uint32_t (*cache_lock)(void);
 void (*cache_unlock)(uint32_t);

};
struct nula_framebuffer {
 uint32_t (*pixels)[NULA_FB_WORDS];
 const uint16_t* rows[NULA_LCD_ROWS+1];
 int active;
 /* Borrowed classic SRAM rows. Menus preserve/restore these before RGB resume.
  * Only 112 of each 244 bytes are used; never touch the row end marker. */
 uint32_t (*packed)[61];
 uint32_t (*cache_lock)(void);
 void (*cache_unlock)(uint32_t);
 uint8_t packed_valid[NULA_FB_ROWS];
 uint32_t packed_writes, rgb_writes;

};
int nula_fb_prepare(struct nula_framebuffer*,const struct nula_fb_ops*);
int nula_fb_activate(struct nula_framebuffer*,const struct nula_fb_ops*);
/* Menus borrow the classic framebuffer without discarding the RGB frame. */
int nula_fb_suspend(struct nula_framebuffer*,const struct nula_fb_ops*,const uint16_t* const* classic_rows);
int nula_fb_release(struct nula_framebuffer*,const struct nula_fb_ops*,const uint16_t* const* classic_rows);
void nula_fb_write_row(struct nula_framebuffer*,unsigned row,const uint32_t rgb565[240]);
int nula_fb_write_packed(struct nula_framebuffer*,unsigned row,const uint32_t indices[80],const uint8_t tags[80],const uint16_t palette[16]);
/* Returns pin-order RGB words, just like pixels[]. Uses a bounded SRAM-only
 * snapshot under the lock, then expands with interrupts enabled. */
int nula_fb_read_row(struct nula_framebuffer*,unsigned row,void* out);
uint32_t nula_fb_pin_order(uint32_t);
#endif
