"""Real MOS typing with the production queue, including a shortened shifted tap."""
from pathlib import Path
import concurrent.futures,json,subprocess
out=Path('results/bbc-scan')
out.mkdir(parents=True, exist_ok=True)
def check(phase):
 p=out/f'typing-{phase}.ram'
 subprocess.run(['build-touch-api/harness','-touch-commands','d41 u41 d41 u41 d0 d30 u30 u0 d30 u30','-touch-at',str(phase),'-cycles',str((phase+100)*40000),'-fake-time','-memory-out',str(p)],stdout=subprocess.DEVNULL,stderr=subprocess.PIPE,check=True)
 b=p.read_bytes();rows=[b[0x7c00+i*40:0x7c00+(i+1)*40].rstrip(b' ') for i in range(25)]
 assert b'>AA!1' in rows,(phase,rows)
 return phase
with concurrent.futures.ThreadPoolExecutor(4) as pool:phases=list(pool.map(check,range(300,350)))
(out/'typing.json').write_text(json.dumps({'phases':phases,'expected':'AA!1','passed':True},indent=2)+'\n')
print('PASS: 50 BBC BASIC phases, exactly AA!1; repeated letters and modifier release')
