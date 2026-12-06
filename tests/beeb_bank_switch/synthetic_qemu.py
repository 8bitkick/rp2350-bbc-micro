"""Execute actual Thumb-2 JIT with synthetic banked 6502 routines."""
from pathlib import Path
import subprocess,os,hashlib,random
root=Path(__file__).resolve().parents[2]
out=root/'host-results'/os.environ.get('TEST_OUTPUT','synthetic');out.mkdir(parents=True,exist_ok=True)
class Asm:
 def __init__(self):self.b=bytearray();self.labels={};self.refs=[]
 def emit(self,*v):self.b.extend(v)
 def label(self,n):self.labels[n]=len(self.b)
 def branch(self,op,n):self.emit(op,0);self.refs.append((len(self.b)-1,n))
 def finish(self):
  for at,n in self.refs:
   d=self.labels[n]-at-1;assert -128<=d<128;self.b[at]=d&255
  return self.b
for variant in ['stable','self_modify','overflow','boundary','reset','hard_reset','deferred_modify','same_value','data_write','opcode_change','length_change','adaptive_cool','reheat'] + [f'random_{n}' for n in range(12)] + [f'addressed_{n}' for n in range(4)]:
 if os.environ.get('CASES') and variant not in os.environ['CASES'].split(','):continue
 a=Asm();a.emit(0x78,0xd8,0xa2,0xff,0x9a)
 if variant=='reheat':a.emit(0xa9,0,0x8d,1,5)
 if variant=='hard_reset':
  a.emit(0xa2,4);a.label('init');a.emit(0x8e,0x30,0xfe,0xa9,0xa9,0x8d,0,0x80,0x8a,0x8d,1,0x80,0xa9,0x60,0x8d,2,0x80,0xe8,0xe0,8);a.branch(0xd0,'init')
 a.emit(0xa0,2 if variant=='overflow' else 100);a.label('outer');a.emit(0xa2,4);a.label('bank')
 a.emit(0x8e,0x30,0xfe)
 if variant=='opcode_change':a.emit(0xa9,0x55)
 if variant=='length_change':a.emit(0xa9,0x77,0x9d,0,0x60)
 addr=0xbffe if variant=='boundary' else 0x8000
 a.emit(0x20,addr&255,addr>>8,0x9d,0,2)
 if variant in ['self_modify','reset','deferred_modify','same_value']:
  a.emit(0xc0,50);a.branch(0xd0,'next');a.emit(0x8a)
  if variant!='same_value':a.emit(0x09,0x10)
  a.emit(0x8d,1,0x80)
  if variant in ['self_modify','reset']:a.emit(0x20,0,0x80,0x9d,0,3)
 if variant=='data_write':a.emit(0x98,0x8d,0,0x90)
 if variant in ['opcode_change','length_change']:
  a.emit(0xc0,50);a.branch(0xd0,'next');a.emit(0xa9,0xa2 if variant=='opcode_change' else 0xad,0x8d,0,0x80)
 a.label('next');a.emit(0xe8,0xe0,8);a.branch(0xd0,'bank');a.emit(0x88);a.branch(0xd0,'outer');a.emit(0xa9,0x5a,0x8d,0x0f,2)
 if variant=='adaptive_cool':a.emit(0xa9,4,0x8d,0x30,0xfe,0x4c,0,0x81)
 if variant=='reheat':
  a.emit(0xad,1,5);a.branch(0xd0,'finished');a.emit(0xee,1,5,0xa9,4,0x8d,0x30,0xfe,0x20,0,0x81,0xa0,100)
  restart=0xc100+a.labels['outer'];a.emit(0x4c,restart&255,restart>>8);a.label('finished')
 stop=0xc100+len(a.b);a.emit(0x4c,stop&255,stop>>8)
 rom=bytearray([0xea])*16384;rom[0]=0x60;code=a.finish();rom[256:256+len(code)]=code
 for v in [0x3ffa,0x3ffc,0x3ffe]:rom[v:v+2]=b'\x00\xc1'
 osfile=out/(variant+'-os.rom');osfile.write_bytes(rom)
 opts=['-jit','-os',str(osfile.relative_to(root)),'-cycles',os.environ.get('TEST_CYCLES','2000000')]
 if os.environ.get('CPU_MODE')=='interp':opts.remove('-jit')
 if variant in ['adaptive_cool','reheat']:opts[opts.index('-cycles')+1]='4000000'
 if variant=='reset':opts+=['-soft-reset-cycle','300000']
 if variant=='hard_reset':opts+=['-hard-reset-cycle','300000']
 for bank in range(4,8):
  data=bytearray(16384);pos=0x3ffe if variant=='boundary' else 8000 if variant=='overflow' else 0
  if variant=='overflow':data[:pos]=bytes([0xea])*pos
  data[pos:pos+2]=bytes([0xa9,bank]);
  if variant!='boundary':data[pos+2]=0x60;data[pos+3]=0x60
  if variant=='adaptive_cool':data[256:262]=bytes([0xee,0,4,0x4c,0,0x81])
  if variant=='reheat':
   delay=Asm();delay.emit(0xa9,4,0x85,0x52);delay.label('outer');delay.emit(0xa2,255);delay.label('mid');delay.emit(0xa0,255);delay.label('inner');delay.emit(0x88);delay.branch(0xd0,'inner');delay.emit(0xca);delay.branch(0xd0,'mid');delay.emit(0xc6,0x52);delay.branch(0xd0,'outer');delay.emit(0x60)
   code=delay.finish();data[256:256+len(code)]=code
  if variant.startswith('random_'):
   rng=random.Random(int(variant.split('_')[1])*4+bank)
   routine=bytearray([0xd8,0x18])
   for _ in range(80):
    op=rng.choice([0xa9,0x69,0xe9,0x29,0x49,0x09,0xc9])
    routine.extend([op,rng.randrange(256)])
    if rng.randrange(4)==0:routine.extend([0x90,1,0xea])
    if rng.randrange(4)==0:routine.extend([0x85,0x70+bank])
   routine.extend([0xa9,bank,0x60]);data[:len(routine)]=routine
  if variant.startswith('addressed_'):
   # Exercise live bank handlers with indexed/page-crossing operands,
   # decimal fallback, stack flags and read/modify/write operations.
   rng=random.Random(int(variant.split('_')[1])*4+bank)
   routine=bytearray([0xa9,0xff,0x85,0xe0,0x85,0xe0+bank,
                      0xa9,5,0x85,0xe1,0x85,0xe1+bank])
   for i in range(40):
    routine.extend([0xf8 if i%3==0 else 0xd8,0x38 if i%2 else 0x18,0xa9,rng.randrange(256)])
    op=rng.choice([0x65,0x75,0x6d,0x7d,0x79,0x61,0x71,0xe5,0xf5,0xed,0xfd,0xf9,0xe1,0xf1])
    routine.extend([op,0xe0] if op in [0x61,0x71,0xe1,0xf1] else
                   [op,0x60] if op in [0x65,0x75,0xe5,0xf5] else [op,0xff,5])
    routine.extend([0x8d,i,7,0x08,0x68,0x8d,i+64,7,0xee,i,6])
   routine.extend([0xd8,0xa9,bank,0x60]);data[:len(routine)]=routine
  file=out/f'{variant}-{bank}.rom' ;file.write_bytes(data);opts+=['-rom',str(bank),str(file.relative_to(root))]
 results=[]
 for mode in ['baseline','cache']:
  mem=out/f'{variant}-{mode}.bin';env=os.environ.copy();env['ELF']=str(root/(os.environ.get('CACHE_BUILD','build-qemu-cache') if mode=='cache' else os.environ.get('BASELINE_BUILD','build-qemu-baseline'))/'harness')
  p=subprocess.run(['sh',str(root/'src/machines/beeb/harness/run_qemu.sh'),*opts,'-memory-out',str(mem.relative_to(root))],cwd=root,env=env,stdout=subprocess.PIPE,stderr=subprocess.STDOUT,timeout=180)
  (out/f'{variant}-{mode}.log').write_bytes(p.stdout);assert p.returncode==0,p.stdout.decode(errors='replace')
  if variant=='overflow' and mode=='cache' and not os.environ.get('EXPECT_CACHE_DISABLED'):
   import re
   assert int(re.search(rb'overflow=(\d+)',p.stdout).group(1))>0
  if variant=='reheat' and mode=='cache':assert b'entries=2 cooldowns=1' in p.stdout,p.stdout.decode(errors='replace')
  if variant=='adaptive_cool' and mode=='cache' and os.environ.get('EXPECT_ADAPTIVE'):assert b'cooldowns=1' in p.stdout,p.stdout.decode(errors='replace')
  b=mem.read_bytes();assert b[0x20f]==0x5a,(variant,mode,b[0x200:0x210])
  expected=bytes(range(20,24) if variant in ['self_modify','reset','deferred_modify'] else range(4,8))
  if variant=='opcode_change':expected=bytes([0x55])*4
  if variant=='length_change':expected=bytes([0x77])*4
  assert b[0x204:0x208]==expected,(variant,mode,b[0x204:0x208])
  if variant in ['self_modify','reset']:assert b[0x304:0x308]==bytes(range(20,24))
  if variant=='reheat':assert b[0x501]==1 and b[0x52]==0
  results.append(b)
 assert results[0]==results[1],variant
 print('PASS',variant,'full 64 KB state matches; expected routine results correct',flush=True)
