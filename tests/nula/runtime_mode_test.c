/* Same classic pixels with NuLA compiled in but not activated. */
#ifndef RENDER_SOURCE
#define RENDER_SOURCE "../../src/cores/beebjit/render.c"
#endif
#include RENDER_SOURCE
#include <stdio.h>
static unsigned barriers;
void nula_capture_palette_barrier(struct render_struct* r,int32_t y,uint32_t* p,unsigned n){(void)r;(void)y;(void)p;(void)n;barriers++;}
int main(void) {
 struct render_struct r={0};unsigned hash=2166136261u;
 for(unsigned set=0;set<32;set++) {
  for(unsigned i=0;i<16;i++) {
   unsigned c=i&7;
   render_set_palette(&r,i,i>=8?0:0xff000000u|((c&1)?0xff0000:0)|((c&2)?0xff00:0)|((c&4)?0xff:0));
   render_set_physical_color(&r,i,(i+set)%16);
  }
  r.is_flash=set&1;
  for(unsigned mode=0;mode<8;mode++) {
   const unsigned widths[]={8,8,8,8,16,16,16,16},counts[]={8,4,2,1,16,8,4,2};
   struct render_table_1MHz table={0};r.render_mode=mode;r.packed_codes_valid=0;
   render_generate_packed_table(&r,(uint32_t*)&table,widths[mode]/8,counts[mode]);
   for(unsigned i=0;i<256*widths[mode]/8;i++) hash=(hash^((uint32_t*)&table)[i])*16777619u;
  }
 }
 uint32_t pixels[2]={0x01234567,0x89abcdef};
 r.p_render_pos_row=pixels;r.cursor_segment_index=0;r.cursor_segments[0]=1;
 render_check_cursor(&r,pixels,pixels+1,1);
 assert(pixels[0]==(0x01234567^0x77777777));
 assert(pixels[1]==(0x89abcdef^0x77777777));
 assert(!barriers);
 printf("classic bitmap/cursor hash=%08x\n",hash);
#if BEEBJIT_NULA_INDEXED_EXPERIMENT
 assert(!render_nula_indexed_active(&r));
 r.render_tables_built=1;render_set_palette(&r,2,0xff123456);assert(!r.render_tables_built);
 r.packed_codes_valid=~0u;render_nula_enable_indexed(&r);
 assert(render_nula_indexed_active(&r));assert(!r.packed_codes_valid);
 for(unsigned i=0;i<80;i++)assert(r.nula_row_tags[i]==4);
 r.nula_row_tags[30]=1;r.render_tables_built=1;
 render_nula_enable_indexed(&r);assert(r.nula_row_tags[30]==1 && r.render_tables_built==1);
 render_set_palette(&r,2,0xff654321);assert(r.render_tables_built==1);
 puts("PASS: inactive classic rendering, explicit activation, legacy prefix and idempotent activation");
#endif
}
