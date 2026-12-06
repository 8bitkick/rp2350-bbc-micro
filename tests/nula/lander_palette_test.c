#include "indexed_scanline.h"
#include "lander_palettes.h"
#include <assert.h>
#include <stdio.h>
static void check(const unsigned char* bytes,unsigned length){
 struct nula_scanline s={0};unsigned palette[16]={0};
 for(unsigned i=0;i<length;i+=2){unsigned slot=bytes[i]>>4,c=((bytes[i]&15)<<8)|bytes[i+1];palette[slot]=c;nula_palette(&s,slot,c);}
 for(unsigned slot=0;slot<16;slot++){
  unsigned c=palette[slot],r=(c>>8)*17,g=((c>>4)&15)*17,b=(c&15)*17;
  unsigned expect=((r>>3)<<11)|((g>>2)<<5)|(b>>3);
  uint32_t w=slot*0x11111111u;nula_begin_row(&s);nula_draw(&s,&w,1);
  for(unsigned i=0;i<3;i++){assert((s.row[i]&65535)==expect);assert((s.row[i]>>16)==expect);}
 }
}
int main(void){check(option3,sizeof option3);check(option4,sizeof option4);puts("PASS: both captured Lander palettes, all 16 slots, six output pixels per slot");}
