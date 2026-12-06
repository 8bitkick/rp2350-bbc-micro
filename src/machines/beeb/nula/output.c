#include "output.h"
#include "diagnostics.h"
#include "framebuffer.h"
#include "indexed_scanline.h"
#include "render.h"
#include "disc.h"
#include "os_embedded.h"
#include "beebjit_wire.h"
#include "presto_nula_display.h"
#include <assert.h>
#include <stdio.h>

extern void* beebjit_embedded_try_malloc_big(size_t);
extern uint32_t render_nula_test_palette(struct render_struct*,unsigned);
extern uint32_t render_nula_test_version(struct render_struct*);
extern const uint8_t* render_nula_test_tags(struct render_struct*);
static struct render_struct* renderer;
static struct nula_framebuffer fb;
static struct nula_scanline line;
static const uint16_t* const* classic;
static void (*finish_scaler)(void);
static uint32_t palette_version=~0u;
static int32_t pending_row=-1;
static bool enabled,failed,row_palette_changed;
static void* allocate(void* unused,size_t bytes){(void)unused;return beebjit_embedded_try_malloc_big(bytes);}
static int reclaim(void* unused){(void)unused;return disc_reclaim_clean_cache();}
static void release(void* unused,void* p){(void)unused;beebjit_embedded_free(p);}
static int switch_display(void* unused,int rgb,const uint16_t* const* rows){(void)unused;return board_display_switch_nula(rgb,rows);}
static const struct nula_fb_ops ops={NULL,allocate,reclaim,release,switch_display,board_nula_cache_lock,board_nula_cache_unlock};
static int read_row(unsigned row,void* out){return nula_fb_read_row(&fb,row,out);}

void beeb_nula_output_init(struct render_struct* r,const uint16_t* const* rows,void (*wait_scaler)(void)){
 renderer=r;classic=rows;finish_scaler=wait_scaler;
 /* This machine owns 256 contiguous classic rows, even though its LCD table
  * repeats them. They are idle while RGB output is active. */
 if(rows && rows[0]){
  for(unsigned y=0;y<480;y++)assert(rows[y]==rows[0]+(y*256/480)*122);
  fb.packed=(uint32_t (*)[61])(uintptr_t)rows[0];
 }
 board_display_nula_reader(read_row);

}
int beeb_nula_request_output(struct render_struct* r){
 if(enabled)return 1;
 if(failed || r!=renderer)return 0;
 /* No producer commands may run while allocation/reclamation or display
  * ownership changes. A wire fence also publishes all consumer state. */
 beeb_nula_diag_stage(1,0);
 beebjit_wire_sync();
 if(finish_scaler)finish_scaler();
 beeb_nula_diag_stage(2,0);
 if(!nula_fb_prepare(&fb,&ops) || !nula_fb_activate(&fb,&ops)){
  nula_fb_release(&fb,&ops,classic);failed=true;
  puts("#nula: RGB output unavailable; no SRAM fallback");return 0;
 }
 beeb_nula_diag_stage(3,0);
 render_nula_enable_indexed(renderer);
 enabled=true;
 beeb_nula_diag_stage(4,0);
 puts("#nula: RGB565 output active, 246784 bytes PSRAM");
 return 1;
}
static void span(struct render_struct* r,int32_t row,uint32_t* pixels,unsigned end){
 assert(end<=80);
 if(pending_row<0){nula_begin_row(&line);pending_row=row;}
 assert(pending_row==row);
 unsigned start=line.words/3;
 if(end<=start)return;
 uint32_t version=render_nula_test_version(r);
 if(version!=palette_version){
  if(start)row_palette_changed=true;
  uint16_t colors[16];
  for(unsigned i=0;i<16;i++){
   uint32_t c=render_nula_test_palette(r,i);
   colors[i]=((c>>12)&0xf00)|((c>>8)&0xf0)|((c>>4)&15);
  }
  nula_palette_batch(&line,colors);palette_version=version;
 }
 nula_draw_tagged(&line,pixels+start,render_nula_test_tags(r)+start,end-start);
}
void nula_capture_palette_barrier(struct render_struct* r,int32_t row,uint32_t* pixels,unsigned end){
 if(enabled && row>=0 && (unsigned)row<512)span(r,row,pixels,end);
}
bool beeb_nula_output_row(uint32_t row,uint32_t* pixels){
 if(!enabled)return false;
 if(row<512){
  beeb_nula_diag_stage(5,row);
  span(renderer,(int32_t)row,pixels,80);
  beeb_nula_diag_stage(6,row);
  if(row_palette_changed || !nula_fb_write_packed(&fb,row>>1,pixels,render_nula_test_tags(renderer),line.palette))
   nula_fb_write_row(&fb,row>>1,line.row);
  row_palette_changed=false;
  beeb_nula_diag_stage(7,row);
  pending_row=-1;
 }
 return true;
}
bool beeb_nula_menu(bool active){
 if(!enabled)return true;
 beebjit_wire_sync();
 if(finish_scaler)finish_scaler();
 return active?nula_fb_suspend(&fb,&ops,classic):nula_fb_activate(&fb,&ops);
}

void beeb_nula_reset(void){
 if(!enabled)return;
 beebjit_wire_sync();
 pending_row=-1;
 row_palette_changed=false;
 palette_version=~0u;
 /* Keep storage until reboot: menu row tables can still refer to it while
  * a guest reset is requested. Reset palettes are drawn by the same path. */
}
