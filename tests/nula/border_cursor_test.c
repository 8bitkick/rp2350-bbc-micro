#include "../../src/cores/beebjit/render.c"
#include "indexed_scanline.h"
#include <stdio.h>
void nula_capture_palette_barrier(struct render_struct* r,int32_t row,uint32_t* pixels,unsigned end){(void)r;(void)row;(void)pixels;(void)end;}
int main(void){
 struct nula_scanline s={0};uint32_t words[80];uint8_t tags[80];
 unsigned seed=35;
 for(unsigned run=0;run<1000;run++){
  unsigned pal[16];
  for(unsigned i=0;i<16;i++){seed=seed*1664525u+1013904223u;unsigned c=(seed>>8)&4095;pal[i]=c;nula_palette(&s,i,c);}
  nula_palette(&s,0,0xf0f);pal[0]=0xf0f; /* Black must not become magenta. */
  for(unsigned i=0;i<80;i++){seed=seed*1664525u+1013904223u;words[i]=seed;tags[i]=(run%10==0)?1:(run+i)%5;}
  nula_begin_row(&s);nula_draw_tagged(&s,words,tags,80);
  for(unsigned i=0;i<80;i++)for(unsigned x=0,j=0;x<8;x++)if(x%4!=3){
   unsigned idx=(words[i]>>(x*4))&15,c=pal[idx],expected=0;
   if(tags[i]==4){expected=((idx&4)?0xf800:0)|((idx&2)?0x7e0:0)|((idx&1)?31:0);}
   else {
    if(tags[i]&1){unsigned r=(c>>8)*17,g=((c>>4)&15)*17,b=(c&15)*17;expected=((r>>3)<<11)|((g>>2)<<5)|(b>>3);}
    if(tags[i]&2)expected^=65535;
   }
   unsigned pos=i*6+j++;assert(((s.row[pos/2]>>(16*(pos%2)))&65535)==expected);
  }
 }
 /* Actual cursor routine must preserve bitmap indices and invert teletext codes. */
 struct render_struct r={0};
#if BEEBJIT_NULA_INDEXED_EXPERIMENT
 render_nula_enable_indexed(&r);
#endif
uint32_t buffer[2]={0x01234567,0x89abcdef};
 r.p_render_pos_row=buffer;r.cursor_segment_index=0;r.cursor_segments[0]=1;
 render_check_cursor(&r,buffer,buffer+1,1);assert(buffer[0]==0x01234567 && buffer[1]==0x89abcdef);assert(r.cursor_segment_index==1);
 r.is_teletext=1;r.cursor_segment_index=0;render_check_cursor(&r,buffer,buffer+1,1);
 assert(buffer[0]==(0x01234567^0x77777777) && buffer[1]==(0x89abcdef^0x77777777));
 puts("PASS: 1000 mixed rows, nonblack palette 0, literal borders, RGB cursor inversion and legacy teletext; actual cursor routine");
}
