#ifndef RENDER_SOURCE
#define RENDER_SOURCE "../../src/cores/beebjit/render.c"
#endif
#include RENDER_SOURCE
#include "../../src/machines/beeb/harness/harness_host.h"
#include <stdio.h>
static struct render_struct r;
static uint32_t pixels[160];static uint8_t data[80];static volatile unsigned sink;
void nula_capture_palette_barrier(struct render_struct* p,int32_t row,uint32_t* px,unsigned n){(void)p;(void)row;(void)px;(void)n;}
int main(void){
 r.is_clock_2MHz=1;r.is_row_mode=1;r.stride=80;r.render_tables_built=1;
 r.p_render_pos_row=pixels;r.p_render_table_2MHz=&r.render_table_mode0;
 for(unsigned i=0;i<256;i++)r.render_table_mode0.values[i].host_pixels[0]=i*0x1234567u;
 for(unsigned i=0;i<80;i++)data[i]=i*7;
 for(unsigned span=1;span<=80;span*=80){
  uint64_t start=harness_host_cycles();
  for(unsigned line=0;line<10000;line++){
   r.p_render_pos=pixels;r.p_row_dirty_start=pixels+80;r.p_row_dirty_end=pixels;r.horiz_beam_pos=0;
   for(unsigned x=0;x<80;x+=span)render_render_bitmap_run(&r,data+x,span);
   sink+=pixels[line%80];
  }
  printf("span=%u instructions_per_row=%llu checksum=%08x\n",span,(harness_host_cycles()-start)/10000,sink);
 }
}
