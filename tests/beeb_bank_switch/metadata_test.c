#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "bbc.h"
#include "jit_metadata.h"
#include "asm/asm_jit.h"
uint8_t g_bbc_page_flags[257];
void* util_mallocz(size_t n) { return calloc(1,n); }
void util_free(void* p) { free(p); }
static uintptr_t patched[65536];
static unsigned patches;
void asm_jit_invalidate_code_at(void* p) { assert(patches<65536); patched[patches++]=(uintptr_t)p; }
int asm_jit_is_invalidated_code_at(void* p) { (void)p; return 0; }
static void old_range(struct jit_metadata* m,uint16_t start,uint32_t len) {
  for(uint32_t i=start;i<(uint32_t)start+len;i++) {
    int32_t b=jit_metadata_get_code_block(m,i);
    if(b==(int32_t)i) asm_jit_invalidate_code_at(jit_metadata_get_host_jit_ptr(m,i));
    if(b!=-1)jit_metadata_set_code_block(m,i,-1);
    jit_metadata_make_jit_ptr_no_code(m,i);
  }
}
static uint32_t seed=0x654321;
static uint32_t rnd(void) { seed^=seed<<13;seed^=seed>>17;seed^=seed<<5;return seed; }
static void change(struct jit_metadata* m,unsigned a,unsigned op,uint32_t v) {
  switch(op) {
    case 0:jit_metadata_set_jit_ptr(m,a,v);break;
    case 1:jit_metadata_set_code_block(m,a,a);break;
    case 2:jit_metadata_set_code_block(m,a,a? a-1:0);break;
    case 3:jit_metadata_make_jit_ptr_dynamic(m,a);break;
    case 4:jit_metadata_make_jit_ptr_no_code(m,a);break;
    case 5:jit_metadata_set_code_block(m,a,-1);break;
  }
}
static uint32_t pa[65536],pb[65536];
static uintptr_t expected[65536];
int main(void) {
  struct jit_metadata* a=jit_metadata_create((void*)0x10000000,(void*)0x1234,(void*)0x5678,pa);
  struct jit_metadata* b=jit_metadata_create((void*)0x10000000,(void*)0x1234,(void*)0x5678,pb);
  for(unsigned round=0;round<1000;round++) {
    for(unsigned j=0;j<300;j++) { unsigned addr=rnd()&65535,op=rnd()%6;uint32_t v=rnd()&0xffffff;change(a,addr,op,v);change(b,addr,op,v); }
    unsigned start=rnd()&65535,len=rnd()%(65537-start);
    if(round%7==0) {start=0x8000;len=0x4000;}
    if(round%11==0) {start=0;len=65536;}
    if(round%13==0)len=0;
    if(round%17==0) {start=65535;len=1;}
    patches=0;old_range(a,start,len);unsigned n=patches;memcpy(expected,patched,n*sizeof(*patched));
    patches=0;jit_metadata_invalidate_range(b,start,len);
    assert(patches==n && !memcmp(expected,patched,n*sizeof(*patched)));
    assert(!memcmp(pa,pb,sizeof(pa)));
    for(unsigned j=0;j<65536;j++) assert(jit_metadata_get_code_block(a,j)==jit_metadata_get_code_block(b,j));
  }
  puts("PASS: 1000 randomized sequences, full/partial/empty/boundary ranges, dynamic pointers, block heads and continuations; exact metadata and patch order match");
  for(unsigned density=0;density<3;density++) {
    double elapsed[2];
    for(unsigned impl=0;impl<2;impl++) {
      struct jit_metadata* m=impl?b:a;clock_t t=clock();
      for(unsigned rep=0;rep<10000;rep++) {
        unsigned count=density==0?0:density==1?32:16384;
        for(unsigned j=0;j<count;j++) {unsigned addr=0x8000+j;jit_metadata_set_jit_ptr(m,addr,0x10000+addr);jit_metadata_set_code_block(m,addr,addr);}
        patches=0;if(impl)jit_metadata_invalidate_range(m,0x8000,0x4000);else old_range(m,0x8000,0x4000);
      }
      elapsed[impl]=(double)(clock()-t)/CLOCKS_PER_SEC;
    }
    printf("host %s: old %.6fs new %.6fs ratio %.2fx (includes population)\n",density==0?"empty":density==1?"32-byte":"full-bank",elapsed[0],elapsed[1],elapsed[0]/elapsed[1]);
  }
  jit_metadata_destroy(a);jit_metadata_destroy(b);
}
