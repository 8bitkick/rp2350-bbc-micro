"""Exercise production Master framebuffer handshake with an in-flight render model."""
from pathlib import Path
import subprocess, tempfile
root=Path(__file__).resolve().parents[2]
s=(root/'src/machines/master/main.c').read_text()
def block(start):
    a=s.index(start); b=s.index('{',a); depth=1; e=b+1
    while depth:
        depth+=(s[e]=='{')-(s[e]=='}'); e+=1
    return s[a:e]
fn=block('uint32_t *machine_status_framebuffer(')
ack=block('if (s_status_ack != s_status_request)')
code='''#include <assert.h>
#include <stdint.h>
#include <stdbool.h>
static volatile bool s_render_started,s_status_request,s_status_ack;
static uint32_t pixels[256*61];
static unsigned outstanding,steps;
static uint32_t *panel_status_buffer(void){return pixels;}
static void __dmb(void){}
static void __sev(void){}
static void __wfe(void){
 ++steps; assert(steps<100);
 if(outstanding){--outstanding;return;}
'''+ack+'''\n}
'''+fn+'''
int main(void){
 assert(machine_status_framebuffer(true)==pixels && steps==0);
 machine_status_framebuffer(false);assert(steps==0);
 s_render_started=true;outstanding=3;
 machine_status_framebuffer(true);
 assert(!outstanding && s_status_ack && steps==4);
 machine_status_framebuffer(false);
 assert(!s_status_ack && steps==5);
 for(unsigned i=0;i<1000;i++){
   steps=0;outstanding=i%5;
   machine_status_framebuffer(true);assert(s_status_ack&&!outstanding);
   machine_status_framebuffer(false);assert(!s_status_ack);
 }
}
'''
with tempfile.TemporaryDirectory() as t:
 p=Path(t);(p/'test.c').write_text(code)
 subprocess.run(['cc','-std=c11','-fsanitize=address,undefined',str(p/'test.c'),'-o',str(p/'test')],check=True)
 subprocess.run([str(p/'test')],check=True)
print('Master borrow: pre-core boot, pending render completion, release, 1000 cycles PASS')
