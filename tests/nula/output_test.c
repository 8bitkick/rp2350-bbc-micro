/* Exercise the firmware bridge with real renderer/converter/allocation logic.
 * Only the hardware ownership transfer and PSRAM allocator are substituted. */
#include "../../src/cores/beebjit/render.c"
#include "../../src/machines/beeb/nula/output.c"
#include <stdlib.h>
#include <string.h>
static unsigned allocations,frees,fences,scaler_waits,switches;
static int refuse,fail_alloc,display_rgb;
static const uint16_t*const* display_rows;
void* beebjit_embedded_try_malloc_big(size_t n){allocations++;return fail_alloc?NULL:malloc(n);}
void beebjit_embedded_free(void* p){frees++;free(p);}
int disc_reclaim_clean_cache(void){return 0;}
void beebjit_wire_sync(void){fences++;}
bool board_display_switch_nula(bool rgb,const uint16_t*const* rows){
 if(refuse)return false;
 switches++;display_rgb=rgb;display_rows=rows;return true;
}
uint32_t board_nula_cache_lock(void){return 0;}
void board_nula_cache_unlock(uint32_t irq){assert(!irq);}
void board_display_nula_reader(int (*reader)(unsigned,void*)){(void)reader;}
static void scaler(void){scaler_waits++;}
static unsigned to565(unsigned c){return ((c>>8)&0xf800)|((c>>5)&0x7e0)|((c>>3)&31);}
int main(int argc,char** argv){
 (void)argv;
 struct render_struct r={0};uint32_t pixels[160]={0};const uint16_t* rows[481]={0};
 render_power_on_reset(&r);beeb_nula_output_init(&r,rows,scaler);
 assert(!beeb_nula_output_row(0,pixels));assert(beeb_nula_menu(true));
 assert(!allocations && !switches);
 if(argc>1){
  fail_alloc=1;assert(!beeb_nula_request_output(&r));
  assert(!enabled && !render_nula_indexed_active(&r));assert(allocations==1 && !switches);
  for(unsigned i=0;i<100;i++)assert(!beeb_nula_request_output(&r));
  assert(allocations==1);puts("PASS: PSRAM failure is latched, no allocation loop or SRAM fallback");return 0;
 }
 assert(beeb_nula_request_output(&r));assert(enabled && display_rgb && allocations==1);
 assert(fences==1 && scaler_waits==1);
 for(unsigned i=0;i<16;i++) render_set_palette(&r,i,0xff000000u|i*0x111111u);
 memset(r.nula_row_tags,1,80);
 for(unsigned x=0;x<80;x++)pixels[x]=0x76543210u;
 assert(beeb_nula_output_row(0,pixels));
 for(unsigned x=0;x<480;x++){
  unsigned idx=(x/6)*8+(x%6)+(x%6>=3);idx%=8;
  unsigned expected=to565(r.palette[idx]);
  uint32_t v=nula_fb_pin_order(fb.pixels[0][x/2]);assert(((v>>(16*(x&1)))&65535)==expected);
 }
 /* A MODE 2 row uses SRAM, while a mid-line palette change must retain
  * both palettes through the original RGB fallback. */
 static uint32_t cache[256][61];fb.packed=cache;
 for(unsigned x=0;x<80;x++)pixels[x]=0x11111111u;
 assert(beeb_nula_output_row(4,pixels));assert(fb.packed_valid[2]);
 uint32_t decoded[240];assert(nula_fb_read_row(&fb,2,decoded));
 for(unsigned x=0;x<240;x++)assert(nula_fb_pin_order(decoded[x])==line.row[x]);
 nula_capture_palette_barrier(&r,6,pixels,40);
 render_set_palette(&r,1,0xffff0000u);
 assert(beeb_nula_output_row(6,pixels));assert(!fb.packed_valid[3]);
 assert(!nula_fb_read_row(&fb,3,decoded));
 for(unsigned x=0;x<240;x++)assert(nula_fb_pin_order(decoded[x])==line.row[x]);
 assert(decoded[0]!=decoded[239]);
 /* Return to the original source pattern for the reset assertions below. */
 for(unsigned x=0;x<80;x++)pixels[x]=0x76543210u;
 for(unsigned menu=0;menu<1000;menu++){
  assert(beeb_nula_menu(true));assert(!display_rgb && display_rows==rows);
  refuse=1;assert(!beeb_nula_menu(false));assert(!display_rgb);
  refuse=0;assert(beeb_nula_menu(false));assert(display_rgb && display_rows==fb.rows);
 }
 assert(allocations==1 && !frees);
 /* Palette reset must invalidate the RGB cache even without FE23 writes. */
 uint32_t version=render_nula_test_version(&r);
 render_power_on_reset(&r);assert(render_nula_test_version(&r)!=version);
 beeb_nula_reset();assert(pending_row==-1);
 assert(beeb_nula_output_row(2,pixels));
 for(unsigned x=0;x<480;x++){
  unsigned idx=((x%6)+(x%6>=3))%8;
  unsigned expected=to565(r.palette[idx]);
  uint32_t v=nula_fb_pin_order(fb.pixels[1][x/2]);assert(((v>>(16*(x&1)))&65535)==expected);
 }
 assert(nula_fb_release(&fb,&ops,rows));assert(frees==1);
 puts("PASS: firmware bridge activation, RGB rows, 1000 menu cycles, refused transfers and guest palette reset");
}
