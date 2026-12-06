#!/usr/bin/env python3
"""Exercise real Beeb RAM disk syscalls and sector export with the SD writer."""
from pathlib import Path
import tempfile,subprocess
root=Path(__file__).resolve().parents[2]
src=(root/'src/machines/beeb/beeb_machine.c').read_text()
def function(name):
 a=src.index(name+'('); a=src.rfind('\n',0,src.rfind('\n',0,a))+1
 b=src.index('{',a);n=1;e=b+1
 while n:
  n+=(src[e]=='{')-(src[e]=='}');e+=1
 return src[a:e]
base=(root/'tests/sd_persist/test.c').read_text().split('static uint64_t now,paused;')[0].replace('#define MACHINE_MASTER 1','#define MACHINE_BEEB 1')
with tempfile.TemporaryDirectory() as d:
 p=Path(d);(p/'pico').mkdir()
 (p/'pico/stdio.h').write_text('int stdio_get_until(char*,int,int);\nvoid stdio_put_string(const char*,int,int,int);\n')
 (p/'pico/time.h').write_text('#define at_the_end_of_time 0\n')
 code=base+r'''
#include <fcntl.h>
int stdio_get_until(char*p,int n,int t){(void)p;(void)n;(void)t;return 0;}
void stdio_put_string(const char*p,int n,int a,int b){(void)p;(void)n;(void)a;(void)b;}
#include "romfs.c"
const struct romfs_file romfs_files[]={{0}};
const unsigned romfs_num_files=0;
static uint8_t memory[409600];
static uint8_t*s_drive=memory;
static uint32_t s_drive_size;
static void*s_bbc=(void*)1;
#define DRIVE_IMAGE_MAX 409600
static void bbc_replace_disc(void*a,const char*b,int c,int d){(void)a;(void)b;(void)c;(void)d;}
static void reset_to_boot(void){}
'''+ '\n'.join(function(n) for n in ['machine_drive_load','machine_drive_writes','machine_drive_sector','machine_sd_sector','machine_drive_clean'])+r'''
static uint64_t now;
uint64_t time_us_64(void){return now;}
void frontend_account_pause(uint64_t n){(void)n;}
static int fd;
static bool queued;
struct disc_struct { int unused; };
static struct disc_struct disk;
static void*bbc_get_drive_0(void*p){return p;}
static struct disc_struct*disc_drive_get_disc(void*p){(void)p;return &disk;}
static void disc_flush_writes(struct disc_struct*p){(void)p;if(queued){char data[256];memset(data,0x77,256);assert(_lseek(fd,799*256,SEEK_SET)>=0);assert(_write(fd,data,256)==256);queued=false;}}
'''+function('machine_sd_flush')+r'''
#include "../../src/boards/presto/sd_checkpoint.inc"
#include "../../src/common/sd_persist.c"
int main(void){
 uint8_t original[1024]={0};original[262]=3;original[263]=32;
 FILE*f=fopen("beeb.ssd","wb");assert(f);assert(fwrite(original,1,1024,f)==1024);fclose(f);
 machine_drive_load(original,1024,false,false);assert(s_drive_size==204800);
 sd_persist_attach("beeb.ssd",original,1024);
 fd=_open("drive0.ssd",O_RDWR);assert(fd>=3);
 char sector[256];memset(sector,0x42,256);
 assert(_lseek(fd,0,SEEK_SET)==0);assert(_write(fd,sector,256)==256);
 assert(_lseek(fd,40*10*256,SEEK_SET)>=0);assert(_write(fd,sector,256)==256);
 sd_persist_frame();now=1000001;sd_persist_frame();assert(commits==1&&!failed);
 f=fopen("beeb.ssd","rb");assert(f);assert(fread(sector,1,256,f)==256&&sector[0]==0x42);fseek(f,400*256,SEEK_SET);assert(fread(sector,1,256,f)==256&&sector[0]==0x42);fclose(f);
 // A track buffered by the core must be flushed even before RAM writes change.
 queued=true;assert(sd_persist_sync()&&commits==2);
 f=fopen("beeb.ssd","rb");fseek(f,799*256,SEEK_SET);assert(fread(sector,1,256,f)==256&&sector[0]==0x77);fclose(f);
 assert(machine_sd_sector(-1,0,(uint8_t*)sector)==-1);
 assert(machine_sd_sector(0,10,(uint8_t*)sector)==-1);
 assert(machine_sd_sector(80,0,(uint8_t*)sector)==-1);
 // Reboot/reload reads the persisted bytes back into the production RAM disk.
 _close(fd);f=fopen("beeb.ssd","rb");uint8_t*image=malloc(204800);assert(fread(image,1,204800,f)==204800);fclose(f);
 machine_drive_load(image,204800,false,false);free(image);
 assert(machine_sd_sector(79,9,(uint8_t*)sector)==1&&sector[0]==0x77);
 // Exercise repeated production RAM-file opens, saves, and fresh reloads.
 for(unsigned iteration=0;iteration<1000;iteration++){
  fd=_open("drive0.ssd",O_RDWR);assert(fd>=3);
  memset(sector,iteration&255,256);
  assert(_lseek(fd,21*256,SEEK_SET)>=0);assert(_write(fd,sector,256)==256);
  assert(sd_persist_sync()&&!failed);assert(_close(fd)==0);
  f=fopen("beeb.ssd","rb");image=malloc(204800);assert(f&&image);
  assert(fread(image,1,204800,f)==204800);fclose(f);
  assert(image[21*256]==(iteration&255));
  machine_drive_load(image,204800,false,false);
  sd_persist_attach("beeb.ssd",image,204800);free(image);
 }
 puts("PASS: 1000 repeated save/reload cycles, correct sectors and reusable file slots");
 puts("PASS: real Beeb RAM writes, short SSD expansion, first/middle/last sectors, pending-track flush, reload and bounds");
}
'''
 # Resolve production include paths, since the generated harness lives in /tmp.
 code=code.replace('"../../src/', '"'+str(root/'src')+'/')
 (p/'test.c').write_text(code)
 subprocess.run(['cc','-g','-fsanitize=address,undefined','-DMACHINE_BEEB=1','-I'+str(p),'-I'+str(root/'tests/sd_persist/stubs'),'-I'+str(root/'src/common'),'-I'+str(root/'src/machines/beeb'),str(p/'test.c'),'-o',str(p/'test')],check=True)
 subprocess.run([str(p/'test')],cwd=p,check=True)
