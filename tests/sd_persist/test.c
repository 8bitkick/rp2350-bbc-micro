#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <unistd.h>
#include <sys/stat.h>
#include <errno.h>
#define MACHINE_MASTER 1
#define FR_OK 0
#define FR_NO_FILE 1
#define FA_READ 1
#define FA_WRITE 2
#define FA_CREATE_NEW 4
typedef int FRESULT;
typedef unsigned UINT;
typedef struct { FILE *fp; unsigned size; } FIL;
typedef struct { int unused; } FILINFO;
static const char *failop;
static unsigned failnth, opcount;
static bool fault(const char *op){return failop&&!strcmp(failop,op)&&++opcount==failnth;}
static int f_open(FIL *f,const char *p,int mode){if(fault("open"))return 2;f->fp=fopen(p,mode&FA_WRITE?"wbx":"rb");if(!f->fp)return 2;struct stat st;fstat(fileno(f->fp),&st);f->size=st.st_size;return 0;}
#define f_size(f) ((f)->size)
static int f_read(FIL*f,void*p,UINT n,UINT*got){if(fault("read"))return 2;*got=fread(p,1,n,f->fp);return ferror(f->fp)?2:0;}
static int f_write(FIL*f,const void*p,UINT n,UINT*got){if(fault("write"))return 2;*got=fwrite(p,1,n,f->fp);return ferror(f->fp)?2:0;}
static int f_close(FIL*f){int r=fclose(f->fp);return fault("close")?2:r;}
static int f_sync(FIL*f){return fault("sync")?2:fflush(f->fp);}
static int f_stat(const char*p,FILINFO*i){(void)i;struct stat st;return stat(p,&st)==0?0:errno==ENOENT?1:2;}
static int f_rename(const char*a,const char*b){return fault("rename")?2:rename(a,b);}
static int f_unlink(const char*p){if(fault("unlink"))return 2;return unlink(p)==0?0:errno==ENOENT?1:2;}
static bool card=true, badsector;
static bool mount(void){return card;}
static bool safe_disc_name(const char*n){return n&&*n&&!strchr(n,'/')&&!strchr(n,'\\');}
static void watchdog_update(void){}
static uint64_t now,paused;
static uint32_t writes,cleans;
uint64_t time_us_64(void){return now;}
void frontend_account_pause(uint64_t us){paused+=us;}
uint32_t machine_drive_writes(void){return writes;}
void machine_drive_clean(void){cleans++;}
int machine_sd_sector(int t,int s,uint8_t*out){if(badsector)return -1;if(t==2&&s==1){memset(out,0x5a,256);return 1;}return 0;}
#include "../../src/boards/presto/sd_checkpoint.inc"
#include "../../src/common/sd_persist.c"
static uint8_t original[1024];
static void setup(void){
 failop=NULL;card=true;badsector=false;writes=cleans=0;now=100;paused=0;
 unlink("game.ssd");unlink("game.ssd.presto-bak");unlink("game.ssd.presto-tmp");
 memset(original,0xa3,sizeof original);original[262]=3;original[263]=32;
 FILE*f=fopen("game.ssd","wb");assert(f);assert(fwrite(original,1,sizeof original,f)==sizeof original);fclose(f);
 sd_persist_attach("game.ssd",original,sizeof original);
}
static void original_intact(void){uint32_t h;assert(sd_file_hash("game.ssd",sizeof original,&h));assert(h==hash(original,sizeof original));}
int main(void){
 setup();writes++;sd_persist_frame();assert(!commits);now+=1000001;sd_persist_frame();assert(commits==1&&cleans==1);
 FILE*f=fopen("game.ssd","rb");uint8_t b[256];assert(f);assert(fread(b,1,256,f)==256&&!memcmp(b,original,256));fseek(f,21*256,SEEK_SET);assert(fread(b,1,256,f)==256&&b[0]==0x5a);fseek(f,0,SEEK_END);assert(ftell(f)==204800);fclose(f);
 uint32_t h;assert(sd_file_hash("game.ssd.presto-bak",1024,&h)&&h==hash(original,1024));
 writes++;assert(sd_persist_sync()&&commits==2);
 const char*ops[]={"open","read","write","sync","close","rename","unlink"};
 for(unsigned i=0;i<sizeof ops/sizeof *ops;i++)for(unsigned nth=1;nth<=3;nth++){
  setup();writes++;failop=ops[i];failnth=nth;opcount=0;bool ok=sd_persist_sync();failop=NULL;
  if(!ok){assert(failed&&saved_writes!=writes&&!cleans);original_intact();assert(sd_persist_sync());}
 }
 setup();writes++;card=false;assert(!sd_persist_sync()&&!cleans);card=true;assert(sd_persist_sync());
 setup();writes++;badsector=true;assert(!sd_persist_sync());badsector=false;original_intact();assert(sd_persist_sync());
 setup();writes++;f=fopen("game.ssd","r+b");fputc(0,f);fclose(f);assert(!sd_persist_sync()&&!cleans);
 setup();writes++;assert(rename("game.ssd","game.ssd.presto-bak")==0);assert(sd_recover("game.ssd"));original_intact();
 f=fopen("game.ssd.presto-tmp","wb");fputs("interrupted",f);fclose(f);assert(sd_persist_sync());
 setup();sd_persist_attach("game.dsd",original,sizeof original);writes++;assert(sd_persist_sync()&&!commits);
 setup();writes++;char j[256];sd_persist_json(j,sizeof j);assert(strstr(j,"\"pending\":true"));assert(sd_persist_sync());sd_persist_json(j,sizeof j);assert(strstr(j,"\"pending\":false"));
 puts("PASS: expansion, sector merge, repeated save, backup, recovery, I/O failure retries, source mismatch and status");
}
