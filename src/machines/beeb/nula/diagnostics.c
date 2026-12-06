#include "diagnostics.h"
#include "pico/stdlib.h"
#include "hardware/structs/watchdog.h"
#include "hardware/sync.h"
#include <stdio.h>
#define MAGIC 0xbee80000u
static uint32_t previous[4];
void beeb_nula_diag_init(void){
 for(unsigned i=0;i<4;i++)previous[i]=watchdog_hw->scratch[i];
 watchdog_hw->scratch[0]=MAGIC;
 watchdog_hw->scratch[1]=watchdog_hw->scratch[2]=watchdog_hw->scratch[3]=0;
}
void beeb_nula_diag_stage(uint32_t stage,uint32_t detail){
 /* Keep a fault intact if the other core continues until watchdog reset. */
 if((watchdog_hw->scratch[0]&0xffu)>=0xf0u)return;
 watchdog_hw->scratch[1]=detail;
 __dmb();watchdog_hw->scratch[0]=MAGIC|(get_core_num()<<8)|stage;
}
void beeb_nula_diag_fault(uint32_t pc,uint32_t cfsr,uint32_t bfar){
 watchdog_hw->scratch[0]=MAGIC|(get_core_num()<<8)|0xf0u;
 watchdog_hw->scratch[1]=pc;watchdog_hw->scratch[2]=cfsr;watchdog_hw->scratch[3]=bfar;__dmb();
}
void beeb_nula_diag_panic(uint32_t text,uint32_t lr){
 watchdog_hw->scratch[0]=MAGIC|(get_core_num()<<8)|0xf1u;
 watchdog_hw->scratch[1]=text;watchdog_hw->scratch[2]=lr;watchdog_hw->scratch[3]=0;__dmb();
}
extern void board_nula_display_diag(uint32_t out[8]);
void beeb_nula_diag_json(char* out,uint32_t size){
 uint32_t lcd[8];board_nula_display_diag(lcd);
 int valid=(previous[0]&0xffff0000u)==MAGIC;
 snprintf(out,size,",\"nula_diag\":{\"previous_valid\":%s,\"previous_stage\":%lu,\"previous_core\":%lu,\"previous_detail\":\"%08lx\",\"previous_aux\":\"%08lx\",\"previous_bfar\":\"%08lx\",\"stage\":%lu,\"detail\":%lu,\"lcd_rgb\":%lu,\"lcd_resyncs\":%lu,\"lcd_missed_frames\":%lu,\"lcd_late_max_us\":%lu,\"refill_version\":2,\"refill_misses\":%lu,\"copy_max_us\":%lu,\"refill_calls\":%lu,\"commit_max_us\":%lu}",
 valid?"true":"false",(unsigned long)(valid?previous[0]&255:0),(unsigned long)(valid?(previous[0]>>8)&1:0),
 (unsigned long)(valid?previous[1]:0),(unsigned long)(valid?previous[2]:0),(unsigned long)(valid?previous[3]:0),
 (unsigned long)(watchdog_hw->scratch[0]&255),(unsigned long)watchdog_hw->scratch[1],
 (unsigned long)lcd[0],(unsigned long)lcd[1],(unsigned long)lcd[2],(unsigned long)lcd[3],(unsigned long)lcd[4],(unsigned long)lcd[5],(unsigned long)lcd[6],(unsigned long)lcd[7]);
}
