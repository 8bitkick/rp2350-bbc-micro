#include "direct.h"
#include "../../../src/machines/beeb/nula/indexed_scanline.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static uint32_t seed=731;
static uint32_t rnd(void){seed=seed*1664525u+1013904223u;return seed;}
int main(void){
 struct nula_scanline s={0};struct packed_row p;uint32_t input[80],decoded[240];uint8_t tags[80];
 for(unsigned test=0;test<100000;test++){
  uint16_t palette[16];for(unsigned i=0;i<16;i++)palette[i]=rnd()&4095;
  palette[test%16]=0;nula_palette_batch(&s,palette);
  for(unsigned i=0;i<80;i++){input[i]=rnd();tags[i]=(rnd()>>29)?1:0;}
  nula_begin_row(&s);nula_draw_tagged(&s,input,tags,80);
  assert(packed_row_direct(&p,input,tags,s.palette));
  packed_row_decode(decoded,&p);assert(!memcmp(decoded,s.row,sizeof decoded));
 }
 for(unsigned i=0;i<80;i++)tags[i]=1;
 for(unsigned tag=2;tag<=4;tag++)for(unsigned i=0;i<80;i++){
  tags[i]=tag;assert(!packed_row_direct(&p,input,tags,s.palette));tags[i]=1;
 }
 for(unsigned i=0;i<16;i++)s.palette[i]=i+1;
 tags[79]=0;assert(!packed_row_direct(&p,input,tags,s.palette));
 puts("PASS: 100,000 exact scaled RGB rows, black borders, randomized palettes; cursor/teletext and absent black fall back.");
}
