"""Compile the production key sequencer; exercise durations and mixed producers."""
from pathlib import Path
import subprocess,tempfile
root=Path(__file__).resolve().parents[2]
s=(root/'src/common/api/api.c').read_text()
queue=s[s.index('#define KEYQ'):s.index('// ---- Status')]
# The same exact block is included by the emulator harness integration test.
(root/'tests/touch_keys/queue_under_test.inc').write_text(queue)
preamble='''#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include "api.h"
static unsigned tick,count,breaks;
static bool scanned;
void machine_touch_key_begin(int code){scanned=false;}
bool machine_touch_key_scanned(void){return scanned;}
struct event {unsigned tick,code; bool down;} events[100];
void machine_key(int code,bool down){assert(count<100);events[count++]=(struct event){tick,code,down};}
void machine_break(void){breaks++;}
void api_reply(api_req_t*r,int code,const char*fmt,...){r->code=code;}
'''
checks='''
static void advance(unsigned n){while(n--){tick++;api_frame();}}
static void web(const char*s){api_req_t r={.args=s,.json=true};cmd_keys(&r);assert(r.code==200);}
static void event(unsigned i,unsigned code,bool down){assert(events[i].code==code && events[i].down==down);}
int main(int argc,char**argv){
 int which=atoi(argv[1]);unsigned hold=MACHINE_BEEB?10:5;
 unsigned gap=2;
 advance(20);
 if(which==0){ // Mixed requests cannot shorten or lengthen each other's hold.
  api_touch_keys("d55 u55");web("d55 u55");advance(50);
  assert(count==4);event(0,0x55,true);event(1,0x55,false);
  assert(events[1].tick-events[0].tick==hold);
  assert(events[2].tick-events[1].tick==gap);
  assert(events[3].tick-events[2].tick==3);
 }else if(which==1){
  api_touch_keys("d55 u55 d55 u55");advance(50);assert(count==4);
  assert(events[1].tick-events[0].tick==hold);
  assert(events[2].tick-events[1].tick==gap);
  assert(events[3].tick-events[2].tick==hold);
 }else if(which==2){
  api_touch_keys("d0 d55 u55 u0");advance(50);assert(count==4);
  event(0,0,true);event(1,0x55,true);event(2,0x55,false);event(3,0,false);
  assert(events[1].tick-events[0].tick==hold);
  assert(events[2].tick-events[1].tick==hold);
  assert(events[3].tick==events[2].tick);
 }else if(which==3){
  api_touch_keys("b");web("d55 u55");advance(50);assert(breaks==1&&count==2);
  assert(events[0].tick==26);assert(events[1].tick-events[0].tick==3);
 }else if(which==4){
  web("d55 u55");api_touch_keys("d55 u55");advance(50);assert(count==4);
  assert(events[1].tick-events[0].tick==3);
  assert(events[3].tick-events[2].tick==hold);
 }else if(which==6 && MACHINE_BEEB){
  api_touch_keys("d55 u55");advance(6);assert(count==1);scanned=true;
  advance(1);assert(count==2&&events[1].tick==27);
 }else if(which==7 && MACHINE_BEEB){
  api_touch_keys("d55 u55");advance(1);scanned=true;
  advance(1);assert(count==1);advance(1);assert(count==2&&events[1].tick==23);
 }else if(which==8 && MACHINE_BEEB){
  api_touch_keys("d0 d55 u55 u0");advance(1);scanned=true;
  advance(9);assert(count==1);advance(1);assert(count==2);scanned=true;
  advance(2);assert(count==4);event(2,0x55,false);event(3,0,false);
  assert(events[3].tick==events[2].tick);

 }
 return 0;
}
'''
with tempfile.TemporaryDirectory() as d:
 p=Path(d)/'queue.c';p.write_text(preamble+queue+checks)
 for machine in ('beeb','master'):
  exe=Path(d)/machine
  subprocess.run(['cc','-std=c11','-fsanitize=address,undefined','-I'+str(root/'src/common/api'),*[f'-DMACHINE_{m.upper()}={int(machine==m)}' for m in ('beeb','master')],str(p),'-o',str(exe)],check=True)
  for case in range(9):subprocess.run([str(exe),str(case)],check=True)
  print(machine+': PASS mixed web/touch, repeat, modifiers, BREAK and scan timing',flush=True)
