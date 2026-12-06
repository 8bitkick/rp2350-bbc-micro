#include "indexed_scanline.h"
#include "../../src/machines/beeb/harness/harness_host.h"
#include <stdio.h>
static struct nula_scanline s;
static uint32_t indices[80];
static uint8_t bitmap_tags[80],mixed_tags[80];
static volatile uint32_t sink;
static void run(unsigned scenario) {
 for(unsigned line=0;line<1000;line++){
  nula_begin_row(&s);
  if(scenario==3 || scenario==4){
   uint16_t palette[16];for(unsigned i=0;i<16;i++)palette[i]=(i*273+(scenario==3?line:0))&4095;
#ifdef NULA_BATCH_BENCH
   nula_palette_batch(&s,palette);
#else
   for(unsigned i=0;i<16;i++)nula_palette(&s,i,palette[i]);
#endif
  }
  if(scenario>=5)nula_draw_tagged(&s,indices,scenario==5?bitmap_tags:mixed_tags,80);
  else if(scenario==0 || scenario>=3)nula_draw(&s,indices,80);
  else for(unsigned i=0;i<80;i++){
   if(scenario==2)nula_palette(&s,i%16,(line+i)&4095);
   nula_draw(&s,indices+i,1);
  }
  sink+=s.row[line%240];
 }
}
int main(void){
 for(unsigned i=0;i<80;i++){indices[i]=i*0x1234567u;bitmap_tags[i]=1;mixed_tags[i]=i%4;}
 for(unsigned i=0;i<16;i++)nula_palette(&s,i,i*273);
 for(unsigned k=0;k<7;k++){
  uint64_t before=harness_host_cycles();run(k);uint64_t after=harness_host_cycles();
  printf("scenario=%u instructions_per_row=%llu\n",k,(after-before)/1000);
 }
 printf("state=%u row=%u palette=%u pair_table=%u\n",(unsigned)sizeof s,(unsigned)sizeof s.row,(unsigned)sizeof s.palette,(unsigned)sizeof s.pairs);
}
