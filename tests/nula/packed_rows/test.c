#include "codec.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static uint32_t seed=1;
static uint32_t rnd(void){seed=seed*1664525u+1013904223u;return seed;}
int main(void){
 struct packed_row p;uint32_t source[240],decoded[240];
 for(unsigned n=1;n<=16;n++)for(unsigned trial=0;trial<1000;trial++){
  uint16_t palette[16];for(unsigned i=0;i<n;i++)palette[i]=(uint16_t)rnd();
  for(unsigned i=0;i<240;i++)source[i]=palette[rnd()%n]|((uint32_t)palette[rnd()%n]<<16);
  assert(packed_row_encode(&p,source));assert(p.colors<=n);
  packed_row_decode(decoded,&p);assert(!memcmp(source,decoded,sizeof source));
 }
 /* Raster writes can introduce more than 16 actual colours; never approximate. */
 for(unsigned i=0;i<240;i++)source[i]=(i*2)|((i*2+1)<<16);
 assert(!packed_row_encode(&p,source));
 /* All RGB565 colours, including collisions in the small hash table. */
 for(unsigned c=0;c<65536;c++){
  for(unsigned i=0;i<240;i++)source[i]=c|(c<<16);
  assert(packed_row_encode(&p,source)&&p.colors==1);
  packed_row_decode(decoded,&p);assert(!memcmp(source,decoded,sizeof source));
 }
 puts("PASS: 81,536 exact RGB565 rows; all solid colours; 1..16-colour randomized rows; >16-colour fallback.");
}
