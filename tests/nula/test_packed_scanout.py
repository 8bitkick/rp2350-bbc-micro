"""Exercise the real driver with real packed cache fetches, not a memcpy mock."""
from pathlib import Path
import subprocess
root=Path(__file__).resolve().parents[2]
(root/'results').mkdir(exist_ok=True)
base=(root/'results/scanout-buffer-test.c').read_text().replace('int main(void){','int legacy_test(void){')
pos=base.rfind('\n}')
base=base[:pos]+'\n return 0;'+base[pos:]
base+='''
#include "../src/machines/beeb/nula/triple.c"
#include "../src/machines/beeb/nula/framebuffer.c"
#include <stdlib.h>
static uint32_t packed_cache[256][61];
static struct nula_framebuffer packed_fb;
static unsigned locked;
static uint32_t cache_lock(void){assert(!locked);locked=1;return 0;}
static void cache_unlock(uint32_t state){assert(locked&&!state);locked=0;}
static void* allocate(void* p,size_t n){(void)p;return calloc(1,n);}
static void release(void* p,void* m){(void)p;free(m);}
static int switch_mode(void* p,int rgb,const uint16_t*const* rows){(void)p;(void)rgb;(void)rows;return 1;}
static int fetch(unsigned row,void* out){return nula_fb_read_row(&packed_fb,row,out);}
int main(void){
 static const struct nula_fb_ops ops={NULL,allocate,NULL,release,switch_mode,cache_lock,cache_unlock};
 packed_fb.packed=packed_cache;assert(nula_fb_prepare(&packed_fb,&ops));
 uint32_t indices[80],expected[241];uint8_t tags[80];uint16_t palette[16];
 for(unsigned i=0;i<80;i++){indices[i]=(i&15)*0x11111111u;tags[i]=1;}
 for(unsigned frame=0;frame<1000;frame++){
  init(frame); /* Legacy table wiring, DMA and source pattern. */
  for(unsigned y=0;y<256;y++){
   for(unsigned i=0;i<16;i++)palette[i]=(frame*131+y*17+i)&65535;
   assert(nula_fb_write_packed(&packed_fb,y,indices,tags,palette));
  }
  board_display_nula_reader(fetch);nula_prefill();
  for(unsigned y=0;y<480;y++){
   assert(fetch(y*256/480,expected));expected[240]=0;
   assert(!memcmp(row_table[y],expected,sizeof expected));
   complete(y);if((y+1)%(frame%9+1)==0||y==479)nula_refill_isr();
  }
  assert(!nula_refill_misses);
  board_display_nula_reader(NULL);
 }
 assert(nula_packed_reads==256000 && nula_rgb_reads==0);
 assert(nula_fb_release(&packed_fb,&ops,classics));
 puts("PASS: actual packed-cache reader through actual guarded driver: 480000 LCD rows, IRQ coalescing 1..9, no misses; 256000 SRAM-only row reads.");
}
'''
p=root/'results/packed-scanout-test.c';p.write_text(base)
exe=p.with_suffix('')
subprocess.run(['cc','-O2','-g','-fsanitize=address,undefined',str(p),'-o',str(exe)],check=True)
subprocess.run([str(exe)],check=True)
