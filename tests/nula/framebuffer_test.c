#include "framebuffer.h"
#include <assert.h>
#include <stdlib.h>
#include <stdio.h>
struct fake {unsigned fail,allocs,reclaims,frees,live;int refuse,rgb;const uint16_t*const* rows;};
static void* alloc(void* p,size_t n){struct fake* s=p;s->allocs++;assert(n==246784);if(s->fail){s->fail--;return NULL;}s->live++;return malloc(n);}
static int reclaim(void* p){((struct fake*)p)->reclaims++;return 1;}
static void release(void* p,void* b){struct fake* s=p;assert(!s->rgb);s->frees++;s->live--;free(b);}
static int sw(void* p,int rgb,const uint16_t*const* rows){struct fake* s=p;if(s->refuse)return 0;s->rgb=rgb;s->rows=rows;return 1;}
static unsigned rev(unsigned x){unsigned r=0;for(unsigned i=0;i<16;i++)r=(r<<1)|((x>>i)&1);return r;}
int main(void){
 for(unsigned c=0;c<65536;c++){uint32_t w=c|((65535-c)<<16),p=nula_fb_pin_order(w);assert((p&65535)==rev(c));assert((p>>16)==rev(65535-c));assert(nula_fb_pin_order(p)==w);}
 struct fake s={0};struct nula_fb_ops o={&s,alloc,reclaim,release,sw};struct nula_framebuffer f={0};const uint16_t* classic[481]={0};
 s.fail=2;assert(nula_fb_prepare(&f,&o));assert(s.reclaims==2 && s.live==1);
 assert(f.rows[480]==NULL);for(unsigned y=0;y<480;y++)assert(f.rows[y]==(const uint16_t*)f.pixels[y*256/480]);
 uint32_t row[240];for(unsigned x=0;x<240;x++)row[x]=x*0x3456789u;
 for(unsigned y=0;y<256;y++){nula_fb_write_row(&f,y,row);for(unsigned x=0;x<240;x++)assert(nula_fb_pin_order(f.pixels[y][x])==row[x]);assert(f.pixels[y][240]==0);}
 s.refuse=1;assert(!nula_fb_activate(&f,&o));assert(!f.active && s.live==1);
 s.refuse=0;assert(nula_fb_activate(&f,&o));s.refuse=1;assert(!nula_fb_release(&f,&o,classic));assert(f.active && s.live==1 && s.frees==0);
 s.refuse=0;
 unsigned allocations=s.allocs;void* retained=f.pixels;
 for(unsigned menu=0;menu<1000;menu++) {
  s.refuse=1;assert(!nula_fb_suspend(&f,&o,classic));assert(f.active && s.rgb);
  s.refuse=0;assert(nula_fb_suspend(&f,&o,classic));assert(!f.active && !s.rgb && s.rows==classic);
  assert(nula_fb_suspend(&f,&o,classic));assert(f.pixels==retained && s.live==1);
  s.refuse=1;assert(!nula_fb_activate(&f,&o));assert(!f.active && !s.rgb);
  s.refuse=0;assert(nula_fb_activate(&f,&o));assert(s.rows==f.rows && f.active);
  assert(s.allocs==allocations && s.frees==0);
  for(unsigned x=0;x<240;x++)assert(nula_fb_pin_order(f.pixels[0][x])==row[x]);
 }
 assert(nula_fb_suspend(&f,&o,classic));
 assert(nula_fb_release(&f,&o,classic));assert(!f.pixels && s.live==0 && s.rows==classic);
 for(unsigned i=0;i<1000;i++){assert(nula_fb_prepare(&f,&o));assert(nula_fb_activate(&f,&o));assert(nula_fb_release(&f,&o,classic));}assert(s.live==0);
 s.fail=1000;unsigned attempts=s.allocs;assert(!nula_fb_prepare(&f,&o));assert(s.allocs-attempts==161 && !f.pixels && !f.active && s.live==0);
 puts("PASS: all 65536 pixel bit patterns; row layout/padding; allocation/reclaim/failure; refused DMA ownership transfers; 1000 menu suspend/resume cycles with retained pixels; 1000 activation/release cycles");
}
