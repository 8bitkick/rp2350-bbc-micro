#include <stdint.h>
#include <stdio.h>
#include <assert.h>
#include "../src/machines/beeb/harness/harness_host.h"
static uint8_t indices[240];
static uint16_t palette[16], scalar[480];
static uint32_t pairs[256], expanded[240];
static volatile uint32_t sink;
__attribute__((noinline)) static void expand_scalar(void) {
 for(unsigned i=0;i<240;i++){scalar[2*i]=palette[indices[i]&15];scalar[2*i+1]=palette[indices[i]>>4];}
}
__attribute__((noinline)) static void expand_pairs(void) {
 for(unsigned i=0;i<240;i++)expanded[i]=pairs[indices[i]];
}
int main(void){
 for(unsigned i=0;i<240;i++)indices[i]=(i*73+9)&255;
 for(unsigned i=0;i<16;i++)palette[i]=i*4099;
 for(unsigned i=0;i<256;i++)pairs[i]=palette[i&15]|((uint32_t)palette[i>>4]<<16);
 expand_scalar();expand_pairs();
 for(unsigned i=0;i<240;i++){assert(scalar[i*2]==(expanded[i]&65535));assert(scalar[i*2+1]==(expanded[i]>>16));}
 uint64_t a=harness_host_cycles();
 for(unsigned n=0;n<1000;n++){expand_scalar();sink+=scalar[n%480];}
 uint64_t b=harness_host_cycles();
 for(unsigned n=0;n<1000;n++){expand_pairs();sink+=expanded[n%240];}
 uint64_t c=harness_host_cycles();
 printf("PASS 480-pixel RGB565 expansion; scalar instructions/row=%llu pair instructions/row=%llu palette=%u pair_table=%u two_rows=%u\n",(b-a)/1000,(c-b)/1000,(unsigned)sizeof palette,(unsigned)sizeof pairs,(unsigned)(2*sizeof expanded));
 return 0;
}
