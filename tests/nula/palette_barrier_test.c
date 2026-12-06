/* Exercise the actual renderer palette-write barrier, not a copied hook. */
#include "../../src/cores/beebjit/render.c"
#include "indexed_scanline.h"
#include <stdio.h>
static struct nula_scanline output;
static unsigned calls;
void nula_capture_palette_barrier(struct render_struct* r,int32_t row,uint32_t* pixels,unsigned end){
 assert(row==0);assert(end<=80);calls++;
 unsigned start=output.words/3;
 if(end<=start)return;
 uint16_t palette[16];
 for(unsigned i=0;i<16;i++){unsigned c=r->palette[i];palette[i]=((c>>12)&0xf00)|((c>>8)&0xf0)|((c>>4)&15);}
 nula_palette_batch(&output,palette);nula_draw(&output,pixels+start,end-start);
}
static unsigned seed=0x1984;
static unsigned next(void){seed^=seed<<13;seed^=seed>>17;seed^=seed<<5;return seed;}
int main(void){
 struct render_struct r={0};
#if BEEBJIT_NULA_INDEXED_EXPERIMENT
 render_nula_enable_indexed(&r);
#endif
uint32_t pair[160]={0};uint16_t expected[480];
 r.p_buffer=pair;r.stride=80;r.row_window_pos=0;r.horiz_beam_window_start_pos=16;
 for(unsigned run=0;run<1000;run++){
  r.is_row_mode=0;
  for(unsigned i=0;i<16;i++){unsigned c=next()&4095;render_set_palette(&r,i,0xff000000|((c>>8)*17<<16)|(((c>>4)&15)*17<<8)|((c&15)*17));}
  r.is_row_mode=1;r.is_row_odd=run&1;r.do_deinterlace_bitmap=0;
  uint32_t* pixels=pair+(r.is_row_odd?80:0);nula_begin_row(&output);
  for(unsigned group=0;group<80;group++){
   uint32_t word=next();pixels[group]=word;
   for(unsigned x=0,j=0;x<8;x++)if(x%4!=3){unsigned c=r.palette[(word>>(x*4))&15];expected[group*6+j++]=((c>>8)&0xf800)|((c>>5)&0x7e0)|((c>>3)&31);}
   r.horiz_beam_pos=16+(group+1)*8;
   unsigned slot=next()&15,c=next()&4095;
   render_set_palette(&r,slot,0xff000000|((c>>8)*17<<16)|(((c>>4)&15)*17<<8)|((c&15)*17));
  }
  nula_capture_palette_barrier(&r,0,pixels,80);
  assert(!memcmp(expected,output.row,sizeof expected));
  unsigned before=calls;render_set_palette(&r,0,r.palette[0]);assert(calls==before);
 }
 printf("PASS: 1000 rows, palette changes at every 8-pixel boundary, both interlace buffers, unchanged writes; %u barriers\n",calls);
}
