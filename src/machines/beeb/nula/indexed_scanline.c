#include "indexed_scanline.h"
#include <assert.h>
void nula_begin_row(struct nula_scanline* s) { s->words = 0; }
void nula_palette(struct nula_scanline* s, unsigned slot, uint16_t rgb444) {
 assert(slot < 16 && rgb444 < 4096);
 unsigned r=(rgb444>>8)*17, g=((rgb444>>4)&15)*17, b=(rgb444&15)*17;
 uint16_t c=((r>>3)<<11)|((g>>2)<<5)|(b>>3);
 if(s->palette[slot]==c)return;
 s->palette[slot]=c;
 /* Only pairs containing this slot change: 31 distinct entries. */
 for(unsigned i=0;i<16;i++){
  s->pairs[(i<<4)|slot]=c|((uint32_t)s->palette[i]<<16);
  s->pairs[(slot<<4)|i]=s->palette[i]|((uint32_t)c<<16);
 }
}
void nula_draw(struct nula_scanline* s, const uint32_t* indices, unsigned words) {
 assert(words <= (240-s->words)/3);
 uint32_t* dst=s->row+s->words;
 for(unsigned i=0;i<words;i++){
  uint32_t w=indices[i];
  dst[0]=s->pairs[w&255];
  dst[1]=s->pairs[((w>>8)&15)|((w>>12)&240)];
  dst[2]=s->pairs[(w>>20)&255];
  dst+=3;
 }
 s->words+=3*words;
}
void nula_black(struct nula_scanline* s, unsigned words) {
 assert(words <= (240-s->words)/3);
 for(unsigned i=0;i<3*words;i++)s->row[s->words++]=0;
}

/* Explicit batch for a known palette upload. No pending work in the pixel path. */
void nula_palette_batch(struct nula_scanline* s, const uint16_t rgb444[16]) {
 unsigned changed=0;
 for(unsigned i=0;i<16;i++){
  unsigned v=rgb444[i];assert(v<4096);
  unsigned r=(v>>8)*17,g=((v>>4)&15)*17,b=(v&15)*17;
  uint16_t c=((r>>3)<<11)|((g>>2)<<5)|(b>>3);
  changed|=s->palette[i]!=c;s->palette[i]=c;
 }
 if(!changed)return;
 for(unsigned hi=0;hi<16;hi++)for(unsigned lo=0;lo<16;lo++)
  s->pairs[(hi<<4)|lo]=s->palette[lo]|((uint32_t)s->palette[hi]<<16);
}

/* Tags apply to 8 source pixels: black, palette-indexed, inverted black,
 * inverted indexed. Coalesce spans to retain the fast batched converter. */
void nula_draw_tagged(struct nula_scanline* s,const uint32_t* indices,const uint8_t* tags,unsigned words){
 /* Common bitmap-only row: inspect four tags per load, then use the
  * unchanged converter once. memcpy permits unaligned tag pointers. */
 unsigned uniform=0;
 for(;uniform+4<=words;uniform+=4){uint32_t v;__builtin_memcpy(&v,tags+uniform,4);if(v!=0x01010101u)break;}
 while(uniform<words && tags[uniform]==1)uniform++;
 if(uniform==words){nula_draw(s,indices,words);return;}
 for(unsigned i=0;i<words;){
  unsigned tag=tags[i],end=i+1;assert(tag<=4);
  while(end<words && tags[end]==tag)end++;
  unsigned start=s->words;
  if(tag==4){
   assert(end-i<=(240-s->words)/3);
   for(unsigned k=i;k<end;k++){
    uint16_t c[6];unsigned out=0;
    for(unsigned x=0;x<8;x++)if(x%4!=3){unsigned v=(indices[k]>>(4*x))&7;c[out++]=((v&4)?0xf800:0)|((v&2)?0x7e0:0)|((v&1)?31:0);}
    for(unsigned j=0;j<3;j++)s->row[s->words++]=c[j*2]|((uint32_t)c[j*2+1]<<16);
   }
  }else if(tag&1)nula_draw(s,indices+i,end-i);else nula_black(s,end-i);
  if(tag&2)for(unsigned j=start;j<s->words;j++)s->row[j]^=0xffffffffu;
  i=end;
 }
}
