#include "../../../src/machines/beeb/nula/framebuffer.h"
#include <assert.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static pthread_mutex_t mutex=PTHREAD_MUTEX_INITIALIZER;
static atomic_int running;
static struct nula_framebuffer f;
static uint32_t cache[256][61];
static uint32_t lock(void){assert(!pthread_mutex_lock(&mutex));return 0;}
static void unlock(uint32_t v){assert(!v);assert(!pthread_mutex_unlock(&mutex));}
static void* alloc(void* c,size_t n){(void)c;return calloc(1,n);}
static void release(void* c,void* p){(void)c;free(p);}
static int sw(void* c,int rgb,const uint16_t*const* rows){(void)c;(void)rgb;(void)rows;return 1;}
static const struct nula_fb_ops ops={NULL,alloc,NULL,release,sw,lock,unlock};
static void write_solid(unsigned color){
 uint32_t input[80];uint8_t tags[80];uint16_t palette[16];
 for(unsigned i=0;i<80;i++){input[i]=0x11111111u;tags[i]=1;}
 for(unsigned i=0;i<16;i++)palette[i]=i?color:0;
 assert(nula_fb_write_packed(&f,0,input,tags,palette));
}
static void* writer(void* unused){(void)unused;for(unsigned i=0;i<100000;i++)write_solid((i&1)?0xffff:0x1f);atomic_store(&running,0);return NULL;}
static void* reader(void* unused){(void)unused;unsigned reads=0;uint32_t out[240];do{
 nula_fb_read_row(&f,0,out);
 uint32_t c=out[0];assert(c==0xffffffffu||c==0xf800f800u);
 for(unsigned i=0;i<240;i++)assert(out[i]==c);
 reads++;
 }while(atomic_load(&running));printf("concurrent complete-row snapshots=%u\n",reads);return NULL;}
int main(void){
 f.packed=cache;assert(nula_fb_prepare(&f,&ops));
 for(unsigned y=0;y<256;y++)cache[y][60]=0xbadc0de;
 /* Packed and fallback transitions preserve pin ordering and exact pixels. */
 uint32_t input[80],rgb[240],out[240];uint8_t tags[80];uint16_t palette[16];
 for(unsigned i=0;i<80;i++){input[i]=(i&15)*0x11111111u;tags[i]=1;}
 for(unsigned i=0;i<16;i++)palette[i]=i*0x1111u;
 for(unsigned i=0;i<240;i++)rgb[i]=i*0x1234567u;
 for(unsigned y=0;y<256;y++){
  assert(nula_fb_write_packed(&f,y,input,tags,palette));nula_fb_read_row(&f,y,out);
  for(unsigned x=0;x<480;x++)assert(((nula_fb_pin_order(out[x/2])>>(16*(x&1)))&65535)==palette[(x/6)&15]);
  nula_fb_write_row(&f,y,rgb);assert(!f.packed_valid[y]);nula_fb_read_row(&f,y,out);
  for(unsigned x=0;x<240;x++)assert(nula_fb_pin_order(out[x])==rgb[x]);
  assert(nula_fb_write_packed(&f,y,input,tags,palette));
 }
 /* Menus borrow first 192 rows and preserve the first 240, as boot_banner.c.
  * The final 16 cache rows are not touched by the menu. */
 uint32_t saved[240][61],before[256][240];const uint16_t* rows[481]={0};
 assert(nula_fb_activate(&f,&ops));
 for(unsigned y=0;y<256;y++)nula_fb_read_row(&f,y,before[y]);
 for(unsigned menu=0;menu<1000;menu++){
  assert(nula_fb_suspend(&f,&ops,rows));memcpy(saved,cache,sizeof saved);memset(cache,0xa5,192*61*4);
  memcpy(cache,saved,sizeof saved);assert(nula_fb_activate(&f,&ops));
  for(unsigned y=0;y<256;y++){nula_fb_read_row(&f,y,out);assert(!memcmp(out,before[y],sizeof out));}
 }
 for(unsigned y=0;y<256;y++)assert(cache[y][60]==0xbadc0de);
 write_solid(0xffff);atomic_store(&running,1);pthread_t a,b;
 assert(!pthread_create(&a,NULL,writer,NULL));assert(!pthread_create(&b,NULL,reader,NULL));
 assert(!pthread_join(a,NULL));assert(!pthread_join(b,NULL));
 assert(nula_fb_release(&f,&ops,rows));
 puts("PASS: packed/RGB transitions, all 256 rows, 1000 menu restores, 100000 concurrent publications; row end markers intact.");
}
