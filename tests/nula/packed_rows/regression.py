"""Run the actual bridge against the preserved pre-cache host executable."""
from pathlib import Path
import subprocess, hashlib, json
root=Path(__file__).resolve().parents[3]
out=root/'results/packed-cache-regression';out.mkdir(exist_ok=True)
scenes={
 'lander3':['-nula','-frame-skip','-big-limit','2490368','-disc','lander/Lander-original.ssd','-autoboot','-keys','650:3','-cycles','100000000'],
 'lander4':['-nula','-frame-skip','-big-limit','2490368','-disc','lander/Lander-original.ssd','-autoboot','-keys','650:4','-cycles','100000000'],
 'solid':['-disc','discs/elite-disc-flicker-free-sth.ssd','-autoboot','-keys','1000:N,1200:SPACE,1400:F0','-cycles','160000000'],
 'bitmap':['-type','MODE 2\rFOR I%=0 TO 7:GCOL 0,I%:MOVE I%*160,0:MOVE I%*160+150,0:PLOT 85,I%*160,900:PLOT 85,I%*160+150,900:NEXT\r','-cycles','12000000'],
 'teletext':['-type','MODE 7\rFOR I%=1 TO 20:PRINT CHR$(129+I% MOD 7);"VIDEO COLOURS ";I%:NEXT\r','-cycles','12000000'],
}
results={}
for name,args in scenes.items():
 traces=[]
 for label,exe in [('baseline','build-lander-firmware-bridge/harness'),('packed','build-nula-packed-cache/harness')]:
  prefix=out/f'{name}-{label}'
  r=subprocess.run([str(root/exe),*args,'-fake-time','-frame-trace','-frame-crc','-memory-out',str(prefix)+'.ram','-ppm',str(prefix)+'.ppm'],cwd=root,check=True,capture_output=True)
  prefix.with_suffix('.log').write_bytes(r.stdout+r.stderr)
  traces.append([line for line in r.stdout.splitlines() if line.startswith((b'frame ',b'RGB_FRAME ',b'end cycles'))])
 assert traces[0]==traces[1],name+' frame mismatch'
 for suffix in ('.ram','.ppm','.ppm.rgb.ppm'):
  assert (out/(name+'-baseline'+suffix)).read_bytes()==(out/(name+'-packed'+suffix)).read_bytes(),name+suffix
 results[name]={'matching_frame_records':len(traces[0]),'ram_and_images_exact':True}
 print('PASS',name,results[name],flush=True)
(out/'results.json').write_text(json.dumps(results,indent=2)+'\n')
