#include "indexed_scanline.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static unsigned seed=0x12345678;
static unsigned random32(void){seed^=seed<<13;seed^=seed>>17;seed^=seed<<5;return seed;}
static unsigned reference565(unsigned c){
 unsigned r=(c>>8)&15,g=(c>>4)&15,b=c&15;
 return (((r<<1)|(r>>3))<<11)|(((g<<2)|(g>>2))<<5)|((b<<1)|(b>>3));
}
static void check_word(struct nula_scanline* s, unsigned offset, uint32_t w,const unsigned* p,int black){
 unsigned out=0;
 for(unsigned x=0;x<8;x++)if(x%4!=3){
  unsigned expect=black?0:reference565(p[(w>>(4*x))&15]);
  unsigned actual=(s->row[offset+out/2]>>(16*(out%2)))&65535;
  assert(actual==expect);out++;
 }
}
int main(void){
 struct nula_scanline s={0};unsigned p[16]={0};
 /* All 4096 colours at all 16 physical slots, including slots 8..15. */
 for(unsigned c=0;c<4096;c++)for(unsigned slot=0;slot<16;slot++){
  p[slot]=c;nula_palette(&s,slot,c);nula_begin_row(&s);
  uint32_t w=slot*0x11111111u;nula_draw(&s,&w,1);check_word(&s,0,w,p,0);
 }
 /* Palette writes at every character boundary, unchanged earlier RGB output,
  * black border independent of palette zero, and scaling across whole rows. */
 for(unsigned line=0;line<10000;line++){
  nula_begin_row(&s);
  for(unsigned group=0;group<80;group++){
   uint32_t previous[240];memcpy(previous,s.row,sizeof previous);
   unsigned slot=random32()&15;p[slot]=random32()&4095;nula_palette(&s,slot,p[slot]);
   assert(!memcmp(previous,s.row,s.words*sizeof(uint32_t)));
   uint32_t w=random32();int black=(group%17==0);
   if(black)nula_black(&s,1);else nula_draw(&s,&w,1);
   check_word(&s,3*group,w,p,black);
  }
  assert(s.words==240);
 }
 /* Batched draw equals one-word spans. */
 struct nula_scanline b=s;uint32_t words[80];for(unsigned i=0;i<80;i++)words[i]=random32();
 nula_begin_row(&s);nula_begin_row(&b);nula_draw(&s,words,80);
 for(unsigned i=0;i<80;i++)nula_draw(&b,words+i,1);
 assert(!memcmp(s.row,b.row,sizeof s.row));
 /* Batch and individual updates must produce identical palettes and pixels. */
 for(unsigned k=0;k<1000;k++){
  uint16_t colors[16];for(unsigned i=0;i<16;i++){colors[i]=random32()&4095;nula_palette(&s,i,colors[i]);}
  nula_palette_batch(&b,colors);nula_begin_row(&s);nula_begin_row(&b);
  nula_draw(&s,words,80);nula_draw(&b,words,80);assert(!memcmp(s.row,b.row,sizeof s.row));
 }
 printf("PASS: 65536 palette cases; 10000 raster-changing rows; borders; scaling; batch/span equivalence; state=%zu bytes\n",sizeof s);
}
