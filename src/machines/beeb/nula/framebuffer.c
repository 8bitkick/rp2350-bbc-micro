#include "framebuffer.h"
#include <assert.h>
#include <string.h>
#if defined(PICO_ON_DEVICE) && PICO_ON_DEVICE
#include "pico.h"
#define NULA_RAM(x) __no_inline_not_in_flash_func(x)
#else
#define NULA_RAM(x) x
#endif
/* The lock never covers PSRAM, encoding or expansion. IRQs are masked before
 * acquiring it on either core, so a same-core interrupt cannot deadlock it. */
static void NULA_RAM(publish_packed)(struct nula_framebuffer* f,unsigned row,const struct triple_row* data){
 uint32_t irq=f->cache_lock();
 if(data)memcpy(f->packed[row],data,sizeof *data);
 f->packed_valid[row]=(data!=NULL);
 f->cache_unlock(irq);
}
static int NULA_RAM(snapshot_packed)(struct nula_framebuffer* f,unsigned row,struct triple_row* data){
 uint32_t irq=f->cache_lock();
 int valid=f->packed_valid[row];
 if(valid)memcpy(data,f->packed[row],sizeof *data);
 f->cache_unlock(irq);
 return valid;
}

uint32_t nula_fb_pin_order(uint32_t v){
#if defined(__arm__) && defined(__thumb__)
 uint32_t r;__asm__("rbit %0, %1\n\tror %0, %0, #16":"=&r"(r):"r"(v));return r;
#else
 v=((v&0x55555555u)<<1)|((v>>1)&0x55555555u);
 v=((v&0x33333333u)<<2)|((v>>2)&0x33333333u);
 v=((v&0x0f0f0f0fu)<<4)|((v>>4)&0x0f0f0f0fu);
 return ((v&0x00ff00ffu)<<8)|((v>>8)&0x00ff00ffu);
#endif
}
int nula_fb_prepare(struct nula_framebuffer* f,const struct nula_fb_ops* o){
 if(f->pixels)return 1;
 f->cache_lock=o->cache_lock;f->cache_unlock=o->cache_unlock;
 /* No SRAM fallback. A bounded reclamation attempt protects against a broken
  * reclaim callback repeatedly claiming success without freeing anything. */
 for(unsigned attempt=0;attempt<=160;attempt++){
  f->pixels=o->try_psram(o->ctx,NULA_FB_ROWS*NULA_FB_WORDS*sizeof(uint32_t));
  if(f->pixels)break;
  if(attempt==160 || !o->reclaim_clean || !o->reclaim_clean(o->ctx))return 0;
 }
 memset(f->pixels,0,NULA_FB_ROWS*NULA_FB_WORDS*sizeof(uint32_t));
 for(unsigned y=0;y<NULA_LCD_ROWS;y++)f->rows[y]=(const uint16_t*)f->pixels[y*NULA_FB_ROWS/NULA_LCD_ROWS];
 f->rows[NULA_LCD_ROWS]=NULL;
 return 1;
}
int nula_fb_activate(struct nula_framebuffer* f,const struct nula_fb_ops* o){
 if(f->active)return 1;
 if(!f->pixels || !o->switch_display(o->ctx,1,f->rows))return 0;
 f->active=1;return 1;
}
int nula_fb_suspend(struct nula_framebuffer* f,const struct nula_fb_ops* o,const uint16_t* const* classic){
 if(f->active){if(!o->switch_display(o->ctx,0,classic))return 0;f->active=0;}
 return 1;
}
int nula_fb_release(struct nula_framebuffer* f,const struct nula_fb_ops* o,const uint16_t* const* classic){
 if(!nula_fb_suspend(f,o,classic))return 0;
 if(f->pixels)o->free_psram(o->ctx,f->pixels);
 memset(f,0,sizeof *f);return 1;
}
void nula_fb_write_row(struct nula_framebuffer* f,unsigned row,const uint32_t rgb565[240]){
 assert(f->pixels && row<NULA_FB_ROWS);
 for(unsigned x=0;x<240;x++)f->pixels[row][x]=nula_fb_pin_order(rgb565[x]);
 f->pixels[row][240]=0; /* RGB PIO consumes one padding word. */
 if(f->packed)publish_packed(f,row,NULL);
 f->rgb_writes++;
}

int nula_fb_write_packed(struct nula_framebuffer* f,unsigned row,const uint32_t indices[80],const uint8_t tags[80],const uint16_t palette[16]){
 assert(row<NULA_FB_ROWS);
 if(!f->packed)return 0;
 struct triple_row packed;
 if(!triple_row_encode(&packed,indices,tags,palette))return 0;
 for(unsigned i=0;i<16;i++)packed.palette[i]=(uint16_t)nula_fb_pin_order(packed.palette[i]);
 publish_packed(f,row,&packed);f->packed_writes++;
 return 1;
}
int nula_fb_read_row(struct nula_framebuffer* f,unsigned row,void* out){
 assert(f->pixels && row<NULA_FB_ROWS);
 struct triple_row packed;
 if(f->packed && snapshot_packed(f,row,&packed)){triple_row_decode(out,&packed);return 1;}
 memcpy(out,f->pixels[row],240*sizeof(uint32_t));return 0;
}
