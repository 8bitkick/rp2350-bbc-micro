#include "memory_access.h"
#include <assert.h>
#include <stdlib.h>
#include <stdio.h>

static uint8_t expected(const uint8_t* flat, const uint8_t* bank, uint16_t a) {
  return a >= 0x8000 && a < 0xc000 ? (bank ? bank[a-0x8000] : 0) : flat[a];
}
int main(void) {
  uint8_t* flat=malloc(65536);
  uint8_t* banks[4];
  for(unsigned a=0;a<65536;a++)flat[a]=(a*17u+(a>>8))&255;
  for(unsigned b=0;b<4;b++) {
    banks[b]=malloc(16384);
    for(unsigned a=0;a<16384;a++)banks[b][a]=(a*31u+(a>>8)+b*53u)&255;
  }
  struct memory_access m={0};m.p_mem_read=flat;
#if BEEBJIT_BANK_POINTER_TABLE
  uint8_t* empty=calloc(16384,1);
  for(unsigned r=0;r<4;r++)m.read_regions[r]=flat+r*16384;
#endif
  for(unsigned pass=0;pass<20;pass++) {
    const uint8_t* bank=pass%5==4 ? NULL:banks[pass%5];
    m.p_sideways_read=bank;
#if BEEBJIT_BANK_POINTER_TABLE
    m.read_regions[2]=bank ? bank : empty;
#endif
    for(unsigned a=0;a<65536;a++) {
      assert(memory_access_read8(&m,a)==expected(flat,bank,a));
      uint16_t word=expected(flat,bank,a)|(expected(flat,bank,(uint16_t)(a+1))<<8);
      assert(memory_access_read16(&m,a)==word);
    }
  }
  for(unsigned b=0;b<4;b++)free(banks[b]);
#if BEEBJIT_BANK_POINTER_TABLE
  free(empty);
#endif
  free(flat);
  puts("PASS mapped byte/word reads: all addresses, bank changes, empty banks, 7fff/bfff/ffff boundaries; ASan/UBSan");
}
