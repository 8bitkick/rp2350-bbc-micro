#include "sd_persist.h"
#if MACHINE_MASTER || MACHINE_BEEB
#include "machine_if.h"
#include "frontend.h"
#include "pico/stdlib.h"
#include <stdio.h>
#include <string.h>
#include <strings.h>
static char name[72];
static uint32_t source_size, source_hash, image_size, saved_writes, seen_writes;
static uint64_t quiet_since, retry_at;
static unsigned commits;
static bool failed;
static uint32_t hash(const uint8_t *p,uint32_t n){uint32_t h=2166136261u;while(n--)h=(h^*p++)*16777619u;return h;}
void sd_persist_detach(void){name[0]=0;failed=false;commits=0;}
void sd_persist_attach(const char *n,const uint8_t *p,uint32_t size){
    sd_persist_detach();
    const char *dot=strrchr(n,'.');
    if(!dot || strcasecmp(dot,".ssd") || strlen(n)>=sizeof name || size<512 || size>204800)return;
    uint32_t sectors=((p[262]&3u)<<8)|p[263];
    if((sectors!=400 && sectors!=800) || size>sectors*256)return;
    strcpy(name,n);source_size=size;source_hash=hash(p,size);image_size=sectors*256;
    saved_writes=seen_writes=machine_drive_writes();quiet_since=time_us_64();retry_at=0;
}
bool sd_persist_sync(void){
    if(!name[0])return true;
    machine_sd_flush(); // Complete the old image before eject or replacement.
    if(saved_writes==machine_drive_writes())return true;
    uint32_t h;
    uint64_t began=time_us_64();
    bool ok=board_sd_checkpoint(name,source_size,source_hash,image_size,&h);
    frontend_account_pause(time_us_64()-began);
    if(!ok){
        failed=true;retry_at=time_us_64()+5000000;return false;
    }
    source_size=image_size;source_hash=h;saved_writes=seen_writes=machine_drive_writes();
    machine_drive_clean();failed=false;commits++;return true;
}
void sd_persist_frame(void){
    if(!name[0])return;
    uint64_t now=time_us_64();uint32_t w=machine_drive_writes();
    if(w!=seen_writes){seen_writes=w;quiet_since=now;}
    if(w!=saved_writes && now-quiet_since>=1000000 && now>=retry_at)sd_persist_sync();
}
void sd_persist_json(char *out,uint32_t n){
    snprintf(out,n,",\"sd_save\":{\"enabled\":%s,\"pending\":%s,\"error\":%s,\"commits\":%u}",
        name[0]?"true":"false",name[0]&&saved_writes!=machine_drive_writes()?"true":"false",failed?"\"SD save failed; original retained or backed up\"":"null",commits);
}
#endif
