/* Bitmap tables + scanline prototype versus existing ARGB renderer.
 * Deliberately excludes cursor, teletext, live video timing and firmware. */
#include "../../src/cores/beebjit/render.c"
#include "indexed_scanline.h"
#include <stdio.h>
static FILE* output;
static uint32_t hash=2166136261u;
static void pixel(unsigned c){hash=(hash^c)*16777619u; unsigned char b[2]={c&255,c>>8}; if(output)assert(fwrite(b,1,2,output)==2); }
int main(int argc, char** argv){
 if(argc==2){output=fopen(argv[1],"wb");assert(output); }
 struct render_struct r={0};
#if BEEBJIT_NULA_INDEXED_EXPERIMENT
 render_nula_enable_indexed(&r);
#endif
struct nula_scanline s={0};
 unsigned cases=0;
 for(unsigned set=0;set<32;set++){
  for(unsigned i=0;i<16;i++){
   unsigned c=(set*113+i*247)&4095;
   unsigned rgb=0xff000000u|((c>>8)*17<<16)|(((c>>4)&15)*17<<8)|((c&15)*17);
   /* First half: unprogrammed flashing slots, then NuLA overrides. */
   if(set<16 && i>=8)rgb=0;
   render_set_palette(&r,i,rgb);nula_palette(&s,i,c);
   render_set_physical_color(&r,i,(i+set)%16);
  }
  r.is_flash=set&1;
  for(unsigned mode=0;mode<8;mode++){
   const unsigned widths[]={8,8,8,8,16,16,16,16};
   const unsigned pixels[]={8,4,2,1,16,8,4,2};
   unsigned width=widths[mode],n=pixels[mode];
   struct render_table_1MHz table={0};
#if BEEBJIT_NULA_INDEXED_EXPERIMENT
   r.render_mode=mode;r.packed_codes_valid=0;
   render_generate_packed_table(&r,(uint32_t*)&table,width/8,n);
#else
   if(width==8)render_generate_2MHz_table(&r,(struct render_table_2MHz*)&table,n);
   else render_generate_1MHz_table(&r,&table,n);
#endif
   for(unsigned byte=0;byte<256;byte++){
#if BEEBJIT_NULA_INDEXED_EXPERIMENT
    nula_begin_row(&s);nula_draw(&s,((uint32_t*)&table)+byte*(width/8),width/8);
    for(unsigned x=0;x<width*3/4;x++)pixel((s.row[x/2]>>(16*(x&1)))&65535);
#else
    const uint32_t* words=((uint32_t*)&table)+byte*width;
    for(unsigned x=0;x<width;x++)if(x%4!=3){unsigned c=words[x];pixel(((c>>8)&0xf800)|((c>>5)&0x7e0)|((c>>3)&31));}
#endif
    cases++;
   }
  }
 }
 if(output)assert(fclose(output)==0);
 printf("cases=%u rgb565_hash=%08x\n",cases,hash);
}
