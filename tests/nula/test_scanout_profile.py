"""Validate sampled timings and JSON using the real driver functions.
Run test_scanout_buffer.py first to generate its C harness.
"""
from pathlib import Path
import subprocess,json
root=Path(__file__).resolve().parents[2]
(root/'results').mkdir(exist_ok=True)
s=(root/'src/boards/presto/presto_lcd.c').read_text()
formatter=s[s.index('void board_nula_perf_json('):s.rindex('#endif')]
mock='''struct qmi_regs {struct {uint32_t timing,rfmt,rcmd;} m[2];};
static struct qmi_regs qmi={{{11,22,33},{44,55,66}}};
#define qmi_hw (&qmi)
static struct {uint32_t ctrl;} xip={77};
#define xip_ctrl_hw (&xip)
'''
base=(root/'results/scanout-buffer-test.c').read_text()
base=base.replace('int main(void){',mock+formatter+'\nint main(void){')
start=base.index(' puts("PASS:')
base=base[:start]+''' assert(nula_perf.read_us==nula_perf.rows*20);
 assert(nula_perf.prefill_us==nula_perf.prefills*8*20);
 assert(nula_perf.irq_us>=nula_perf.read_us+nula_perf.commit_us);
 assert(nula_perf.samples>=nula_perf.irqs/64-1 && nula_perf.samples<=nula_perf.irqs/64+1);
 char output[2048];board_nula_perf_json(output,sizeof output);
 printf("{%s}\\n",output+1);
'''+base[base.index('\n}',start):]
p=root/'results/scanout-profile-accounting.c';p.write_text(base)
exe=p.with_suffix('')
subprocess.run(['cc','-O2','-g','-fsanitize=address,undefined',str(p),'-o',str(exe)],check=True)
r=subprocess.run([str(exe)],check=True,capture_output=True,text=True)
data=json.loads(r.stdout)['nula_perf']
assert data['m0']==[11,22,33] and data['m1']==[44,55,66] and data['xip_ctrl']==77
assert data['rows']>0 and data['read_max_us']==20
print('PASS: sample frequency, read timing totals, prefill timing, IRQ containment, and JSON register values.')
print(json.dumps(data))
