#!/usr/bin/env python3
"""F0 regression using the real SSD, with opt-in VIDEO_SWITCH_TRACE builds.
Usage: solid_launch_test.py SSD OUTDIR COMMAND [COMMAND ARGS ...]
The SSD is read-only. Set SOLID_LAUNCH_FRAMES to comma-separated F0 timings.
"""
import hashlib, json, os, pathlib, subprocess, sys
ssd, out, *command = sys.argv[1:]
assert hashlib.sha256(pathlib.Path(ssd).read_bytes()).hexdigest() == 'a2e42e698e69b1153271fba9f2d39a5d9d9d08e3e37e715e6bb6c5d62a000946', 'Unexpected Solid Elite revision'
out = pathlib.Path(out); out.mkdir(parents=True, exist_ok=True)
results = []
for launch in map(int, os.environ.get('SOLID_LAUNCH_FRAMES', '1400,1401,1402,1403,1404,1405,1410,1420').split(',')):
    end = launch * 40000 + 104000000
    args = ['-fake-time', '-disc', ssd, '-autoboot', '-cycles', str(end),
            '-keys', f'1000:N,1200:SPACE,{launch}:F0', '-frame-crc', '-ppm', str(out / f'launch-{launch}.ppm')]
    result = subprocess.run(command + args, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, check=True, text=True)
    (out / f'launch-{launch}.log').write_text(result.stdout)
    switches = []
    for line in result.stdout.splitlines():
        if line.startswith('clock-switch '):
            d = dict(word.split('=') for word in line.split()[1:])
            if int(d['ticks']) > end - 40000000 and d['val'] in ('c4', 'd8'):
                switches.append(d)
    assert len(switches) > 1800, 'Flight split-screen did not run for the final 20 emulated seconds'
    correct = sum(d['ra'] == '7' and d['row'] == ('23' if d['val'] == 'c4' else '14') for d in switches)
    # A few IRQ-delayed scanlines are permitted by the game. Persistent phase loss is not.
    ratio = correct / len(switches)
    entry = dict(launch_frame=launch, switches=len(switches), correct=correct, ratio=ratio)
    results.append(entry)
    (out / 'results.json').write_text(json.dumps(results, indent=2) + '\n')
    assert ratio > .99, f'Corrupt split-screen timing: {entry}'
    print(f'PASS F0 frame {launch}: {correct}/{len(switches)} correctly phased switches', flush=True)
