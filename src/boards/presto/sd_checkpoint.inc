// Included by presto_sd.c; streaming writes use no full-image SRAM allocation.
#if MACHINE_MASTER || MACHINE_BEEB
#include "sd_persist.h"
#include "machine_if.h"
static uint32_t sd_hash_bytes(uint32_t h,const uint8_t *p,unsigned n){while(n--)h=(h^*p++)*16777619u;return h;}
static bool sd_file_hash(const char *name,uint32_t size,uint32_t *hash){
    FIL f;uint8_t buf[256];UINT got;uint32_t h=2166136261u;
    if(f_open(&f,name,FA_READ)!=FR_OK)return false;
    bool ok=f_size(&f)==size;
    for(uint32_t off=0;ok&&off<size;off+=sizeof buf){
        UINT n=size-off<sizeof buf?size-off:sizeof buf;
        ok=f_read(&f,buf,n,&got)==FR_OK&&got==n;
        if(ok)h=sd_hash_bytes(h,buf,n);
        watchdog_update();
    }
    if(f_close(&f)!=FR_OK)ok=false;
    if(ok)*hash=h;
    return ok;
}
static bool sd_recover(const char *name){
    char backup[96];FILINFO info;snprintf(backup,sizeof backup,"%s.presto-bak",name);
    FRESULT r=f_stat(name,&info);
    if(r==FR_OK)return true;
    if(r!=FR_NO_FILE || f_stat(backup,&info)!=FR_OK)return false;
    return f_rename(backup,name)==FR_OK;
}
bool board_sd_checkpoint(const char *name,uint32_t old_size,uint32_t old_hash,uint32_t size,uint32_t *new_hash){
    char temp[96],backup[96];uint32_t check;
    if(!safe_disc_name(name)||strlen(name)>71||size>204800||!mount())return false;
    if(!sd_recover(name)||!sd_file_hash(name,old_size,&check)||check!=old_hash)return false;
    snprintf(temp,sizeof temp,"%s.presto-tmp",name);snprintf(backup,sizeof backup,"%s.presto-bak",name);
    // Reserved transaction files: the original was verified above, so an interrupted
    // temporary copy can safely be discarded and rebuilt from RAM.
    FRESULT stale=f_unlink(temp);
    if(stale!=FR_OK&&stale!=FR_NO_FILE)return false;
    FIL in,out;uint8_t buf[256];UINT count;uint32_t h=2166136261u;
    if(f_open(&in,name,FA_READ)!=FR_OK)return false;
    if(f_open(&out,temp,FA_WRITE|FA_CREATE_NEW)!=FR_OK){f_close(&in);return false;}
    bool ok=true;
    for(uint32_t off=0;ok&&off<size;off+=256){
        memset(buf,0,sizeof buf);
        if(off<old_size){UINT n=old_size-off<256?old_size-off:256;ok=f_read(&in,buf,n,&count)==FR_OK&&count==n;}
        if(ok&&machine_sd_sector(off/256/10,off/256%10,buf)<0)ok=false;
        if(ok){h=sd_hash_bytes(h,buf,256);ok=f_write(&out,buf,256,&count)==FR_OK&&count==256;}
        watchdog_update();
    }
    if(f_sync(&out)!=FR_OK)ok=false;
    if(f_close(&out)!=FR_OK)ok=false;
    if(f_close(&in)!=FR_OK)ok=false;
    if(ok)ok=sd_file_hash(temp,size,&check)&&check==h;
    if(!ok){f_unlink(temp);return false;}
    // Original is verified and complete. Keep it as backup until the next save.
    FRESULT removed=f_unlink(backup);
    if(removed!=FR_OK&&removed!=FR_NO_FILE){f_unlink(temp);return false;}
    if(f_rename(name,backup)!=FR_OK){f_unlink(temp);return false;}
    if(f_rename(temp,name)!=FR_OK){f_rename(backup,name);f_unlink(temp);return false;}
    *new_hash=h;return true;
}
#endif
