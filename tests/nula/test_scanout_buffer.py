"""Compile the real driver's refill and publication functions with fake DMA.
Checks emitted rows rather than duplicating the refill algorithm. Hardware bus
latency is not modelled; copy time is supplied only for diagnostic accounting.
"""
from pathlib import Path
import subprocess
root=Path(__file__).resolve().parents[2]
(root/'results').mkdir(exist_ok=True)
s=(root/'src/boards/presto/presto_lcd.c').read_text()
a=s.index('#if PRESTO_NULA_DISPLAY_EXPERIMENT\n/* PSRAM')
b=s.index('// RP2350-E5:',a)
body=s[a:b]
p=root/'results/scanout-buffer-test.c'
p.write_text(r'''
#include <stdint.h>
#include <stdbool.h>
#include <string.h>
#include <assert.h>
#include <stdio.h>
typedef unsigned int uint;
#define PRESTO_NULA_DISPLAY_EXPERIMENT 1
#define PRESTO_LCD_TIMING_DMA 1
#define BOARD_DISPLAY_WIDTH 480
#define BOARD_DISPLAY_HEIGHT 480
#define __not_in_flash_func(x) x
struct channel {uintptr_t read_addr;};
struct hw {struct channel ch[4];} hw;
#define dma_hw (&hw)
static unsigned lcd_dma2=1,frame_dma2=2;
static bool nula_rgb565=true,pending_irq;
static const uint16_t *const *volatile row_table,*const *row_table_1;
static const uint16_t *const *pending_rows;
static uint32_t clock_us,copy_count;
static uint32_t time_us_32(void){return clock_us;}
static uint32_t save_and_disable_interrupts(void){return 0;}
static void restore_interrupts(uint32_t state){assert(state==0);}
static void dma_irqn_acknowledge_channel(unsigned irq,unsigned ch){assert(irq==2&&ch==1);pending_irq=false;}
static bool dma_irqn_get_channel_status(unsigned irq,unsigned ch){assert(irq==2&&ch==1);return pending_irq;}
static void *copy(void *d,const void *s,size_t n){clock_us+=20;copy_count++;return memcpy(d,s,n);}
#define memcpy copy
'''+body+r'''
#undef memcpy
static uint32_t source[256][241],classic[480][61];
static const uint16_t *sources[481],*classics[481];
static void init(unsigned seed){
 for(unsigned y=0;y<256;y++)
  for(unsigned x=0;x<241;x++)source[y][x]=(seed<<20)^(y<<10)^x;
 for(unsigned y=0;y<480;y++){
  sources[y]=(const uint16_t*)source[y*256/480];classics[y]=(const uint16_t*)classic[y];
  nula_scan_rows[y]=(const uint16_t*)nula_scan_pixels[nula_source_row(y)%8];
 }
 sources[480]=classics[480]=nula_scan_rows[480]=NULL;
 pending_rows=sources;publish_rows();nula_prefill();
 assert(row_table==nula_scan_rows && nula_source_rows==sources);
 assert(dma_hw->ch[frame_dma2].read_addr==(uintptr_t)&nula_scan_rows[0]);
}
static void complete(unsigned y){
 dma_hw->ch[lcd_dma2].read_addr=(uintptr_t)&row_table[y+2];pending_irq=true;
}
int main(void){
 for(unsigned frame=0;frame<1000;frame++){
  unsigned before=copy_count;
  init(frame);
  unsigned stride=frame%9+1;
  for(unsigned y=0;y<480;y++){
   if(memcmp(row_table[y],sources[y],sizeof source[0])){fprintf(stderr,"frame=%u y=%u completed=%d misses=%u active=%u\n",frame,y,nula_completed,nula_refill_misses,nula_active_source());assert(0);}
   complete(y);
   if((y+1)%stride==0 || y==479)nula_refill_isr();
  }
  assert(nula_completed==255 && nula_refill_misses==0);
  assert(copy_count-before==504); /* 256 PSRAM reads + 248 SRAM commits (prefill is direct). */
  nula_prefill();
  assert(!memcmp(row_table[0],sources[0],sizeof source[0]));
  nula_rgb565=false;pending_rows=classics;publish_rows();
  assert(row_table==classics && nula_source_rows==NULL);
  pending_irq=true;nula_refill_isr();assert(!pending_irq);
  nula_rgb565=true;
 }
 /* An extreme interruption leaves stale rows temporarily, then refills
  * recover within the same frame. Active buffer must not be overwritten. */
 init(1);
 complete(30);
 unsigned active=nula_active_source();
 uint32_t snapshot[241];memcpy(snapshot,nula_scan_pixels[active%8],sizeof snapshot);
 nula_refill_isr();
 assert(nula_refill_misses>0);
 assert(!memcmp(snapshot,nula_scan_pixels[active%8],sizeof snapshot));
 unsigned misses=nula_refill_misses;
 for(unsigned y=31;y<480;y++){
  if(y>=50)assert(!memcmp(row_table[y],sources[y],sizeof source[0]));
  complete(y);nula_refill_isr();
 }
 assert(nula_refill_misses==misses);
 nula_prefill();assert(nula_completed==-1);
 /* First of the doubled lines must not retire/reuse source row zero. */
 unsigned copied=copy_count;complete(0);nula_refill_isr();assert(copy_count==copied);
 complete(1);nula_refill_isr();assert(copy_count==copied+2);
 assert(!memcmp(nula_scan_pixels[0],source[8],sizeof source[8]));
 puts("PASS: 480,000 RGB rows, IRQ coalescing 1..9 LCD rows, 1,000 menu cycles, within-frame recovery, 256 PSRAM copies/frame versus 480, plus 248 SRAM commits.");
}

''')
subprocess.run(['cc','-O2','-g','-fsanitize=address,undefined',str(p),'-o',str(p.with_suffix(''))],check=True)
subprocess.run([str(p.with_suffix(''))],check=True)
