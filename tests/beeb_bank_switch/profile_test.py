from pathlib import Path
import tempfile, subprocess, json
root=Path(__file__).resolve().parents[2]
with tempfile.TemporaryDirectory() as d:
    p=Path(d)
    (p/'test.c').write_text('''#include "bank_profile.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
uint64_t os_time_get_us(void){return 9000000000ULL;}
int main(void){
  g_beeb_bank_profile.switches=5000000000ULL;
  g_beeb_bank_profile.copy_us=6000000000ULL;
  g_beeb_bank_profile.compile_us=7000000000ULL;
  char b[1024];beeb_bank_profile_json(b,sizeof(b));puts(b);
  for(unsigned n=0;n<512;n++){
    memset(b,0x55,sizeof(b));beeb_bank_profile_json(b,n);
    assert((unsigned char)b[n]==0x55);
    if(n)assert(memchr(b,0,n));
  }
}''')
    subprocess.run(['cc','-O2','-fsanitize=address,undefined','-DBEEBJIT_BANK_PROFILE=1','-I',str(root/'src/cores/beebjit'),str(p/'test.c'),str(root/'src/cores/beebjit/bank_profile.c'),'-o',str(p/'test')],check=True)
    text=subprocess.check_output([str(p/'test')],text=True)
    data=json.loads('{'+text.strip()[1:]+'}')['beeb_profile']
    assert data['time_us']==9000000000 and data['switches']==5000000000 and data['copy_us']==6000000000 and data['compile_us']==7000000000
    print('PASS: diagnostic JSON, 64-bit counters and buffer bounds (ASan/UBSan)')
