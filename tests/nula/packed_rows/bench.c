#include "direct.h"
#include "triple.h"
#include "../../../src/machines/beeb/harness/harness_host.h"
#include <assert.h>
#include <stdio.h>
static struct packed_row packed;
static uint32_t source[240],decoded[240];
static volatile uint32_t sink;
static uint32_t indices[80];static uint8_t tags[80];static uint16_t palette[16];
int main(void){
 for(unsigned i=0;i<80;i++){indices[i]=i*0x1234567u;tags[i]=(i<4)?0:1;}
 for(unsigned i=0;i<16;i++)palette[i]=i*0x1111u;
 uint64_t before=harness_host_cycles();
 for(unsigned i=0;i<1000;i++){assert(packed_row_direct(&packed,indices,tags,palette));sink+=packed.indices[i%60];}
 printf("direct_encode_instructions=%llu\n",(harness_host_cycles()-before)/1000);
 struct triple_row t;
 for(unsigned i=0;i<80;i++)indices[i]=(i&15)*0x1111u+(((i+1)&15)*0x11110000u);
 before=harness_host_cycles();
 for(unsigned i=0;i<1000;i++){assert(triple_row_encode(&t,indices,tags,palette));sink+=t.indices[i%20];}
 uint64_t encoded=harness_host_cycles();
 for(unsigned i=0;i<1000;i++){triple_row_decode(decoded,&t);sink+=decoded[i%240];}
 printf("triple_encode_instructions=%llu triple_decode_instructions=%llu state_bytes=%u\n",(encoded-before)/1000,(harness_host_cycles()-encoded)/1000,(unsigned)sizeof t);
 for(unsigned n=1;n<=16;n*=2){
  for(unsigned i=0;i<240;i++)source[i]=((i*2%n)*0x1111u)|(((i*2+1)%n)*0x1111u<<16);
  uint64_t start=harness_host_cycles();
  for(unsigned i=0;i<1000;i++){assert(packed_row_encode(&packed,source));sink+=packed.indices[i%60];}
  uint64_t encoded=harness_host_cycles();
  for(unsigned i=0;i<1000;i++){packed_row_decode(decoded,&packed);sink+=decoded[i%240];}
  uint64_t end=harness_host_cycles();
  printf("colors=%u encode_instructions=%llu decode_instructions=%llu\n",n,(encoded-start)/1000,(end-encoded)/1000);
 }
}
