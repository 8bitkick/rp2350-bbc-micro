import {pathToFileURL} from 'node:url';
import fs from 'node:fs';
import path from 'node:path';
if (!process.argv[2]) throw new Error('Supply the jsbeeb checkout path');
const {MachineSession} = await import(pathToFileURL(path.resolve(process.argv[2], 'src/machine-session.js')));
const out=path.resolve('lander');
function screen(s,name){const a=s._completeFb8,b=Buffer.alloc(1024*625*3);for(let i=0;i<1024*625;i++)for(let c=0;c<3;c++)b[i*3+c]=a[i*4+c];fs.writeFileSync(path.join(out,name+'.ppm'),Buffer.concat([Buffer.from('P6\n1024 625\n255\n'),b]));}
for(const option of [0,3,4]) {
 const s=new MachineSession('B-DFS1.2',{hasVideoNula:option!==0});
 await s.initialise(); await s.boot(30);
 const cpu=s._machine.processor, events=[];
 cpu.debugWrite.add((addr,value)=>{if(addr>=0xfe20&&addr<=0xfe23)events.push({pc:cpu.pc,addr,value});return false;});
 s.loadDisc(path.join(out,'Lander-original.ssd'));
 s.keyDown('ShiftLeft');s.reset(true);await s.runFor(2000000);s.keyUp('ShiftLeft');await s.runFor(18000000);
 screen(s,`startup-${option}`);
 if(option){s.keyDown('Digit'+option);await s.runFor(200000);s.keyUp('Digit'+option);await s.runFor(40000000);screen(s,`game-${option}`);}
 fs.writeFileSync(path.join(out,`trace-${option}.json`),JSON.stringify(events,null,2));
 console.log(JSON.stringify({option,pc:cpu.pc,events:events.length,nula:s._video.ula.inspectNula()}));
}
