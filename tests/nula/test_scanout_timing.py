"""Timing stress of the actual refill code; simulated latency, not a hardware benchmark."""
from pathlib import Path
import subprocess
root=Path(__file__).resolve().parents[2]
(root/'results').mkdir(exist_ok=True)
s=(root/'src/boards/presto/presto_lcd.c').read_text()
body=s[s.index('#if PRESTO_NULA_DISPLAY_EXPERIMENT\n/* PSRAM'):s.index('// RP2350-E5:')]
p=root/'results/scanout-timing-test.c'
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
static uint32_t clock_us;
static uint32_t time_us_32(void){return clock_us;}
static uint32_t save_and_disable_interrupts(void){return 0;}
static void restore_interrupts(uint32_t state){assert(state==0);}
static void dma_irqn_acknowledge_channel(unsigned irq,unsigned ch){assert(irq==2&&ch==1);pending_irq=false;}
static bool dma_irqn_get_channel_status(unsigned irq,unsigned ch){assert(irq==2&&ch==1);return pending_irq;}
static void *model_copy(void *,const void *,size_t);
#define memcpy model_copy
'''+body+r'''
#undef memcpy
static uint32_t source[256][241];
static const uint16_t *sources[481];
static unsigned current_row,next_dma_us,copy_us,stale_rows;
static bool running;
static void advance(unsigned until){
 while(running && current_row<480 && next_dma_us<=until){
  clock_us=next_dma_us;next_dma_us+=34;
  hw.ch[1].read_addr=(uintptr_t)&row_table[current_row+2];
  pending_irq=true;current_row++;
  if(current_row<480 && memcmp(row_table[current_row],sources[current_row],sizeof source[0]))stale_rows++;
 }
 clock_us=until;
}
static void *model_copy(void *d,const void *s,size_t n){
 if(running && current_row<480)assert(d!=(void*)row_table[current_row]);
 advance(clock_us+(s==(const void*)nula_copy_row?3:copy_us));
 if(running && current_row<480)assert(d!=(void*)row_table[current_row]);
 return memcpy(d,s,n);
}
int main(void){
 for(unsigned y=0;y<256;y++)for(unsigned x=0;x<241;x++)source[y][x]=(y<<16)^x;
 for(unsigned y=0;y<480;y++){
  sources[y]=(const uint16_t*)source[y*256/480];
  nula_scan_rows[y]=(const uint16_t*)nula_scan_pixels[nula_source_row(y)%8];
 }
 sources[480]=nula_scan_rows[480]=NULL;
 pending_rows=sources;publish_rows();
 unsigned costs[]={10,20,35,50,60,100,130},delays[]={0,40,100,130,400};
 for(unsigned c=0;c<7;c++)for(unsigned d=0;d<5;d++){
  unsigned total_stale=0,total_misses=0;
  for(unsigned frame=0;frame<30;frame++){
   running=false;copy_us=costs[c];nula_prefill();
   clock_us=0;next_dma_us=34;current_row=0;stale_rows=0;pending_irq=false;nula_refill_misses=0;running=true;
   unsigned guard=0;
   while(current_row<480 || pending_irq){
    assert(++guard<10000);
    if(pending_irq){
     unsigned phase=clock_us%3000;
     /* Shift each frame's interrupt exclusion window through scanout. */
     unsigned start=500+(frame*17)%300;
     if(phase>=start && phase<start+delays[d])advance(clock_us+start+delays[d]-phase);
     nula_refill_isr();
    }else if(current_row<480)advance(next_dma_us);
   }
   total_stale+=stale_rows;total_misses+=nula_refill_misses;
   /* At modest copy times all tested <=130us stalls must be absorbed. */
   if(copy_us<=35 && delays[d]<=130)assert(stale_rows==0 && nula_refill_misses==0);
  }
  printf("copy_us=%u interrupt_stall_us=%u frames=30 stale_rows=%u skipped_rows=%u; active-buffer safety PASS\n",costs[c],delays[d],total_stale,total_misses);
 }
}
''')
subprocess.run(['cc','-O2','-g','-fsanitize=address,undefined',str(p),'-o',str(p.with_suffix(''))],check=True)
subprocess.run([str(p.with_suffix(''))],check=True)
