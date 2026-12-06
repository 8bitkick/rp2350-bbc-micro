"""Real API queue -> BBC keyboard -> Solid Elite title, flight and disc paths.

Run queue_test.py and build the native harness with BEEBJIT_TOUCH_KEYS_TEST first.
--reuse-phase-results verifies prior phase dumps; it does not rerun those cases.
The save test always uses a private, disposable copy of the input SSD.
"""
import argparse
import concurrent.futures
import hashlib
import json
import shutil
import subprocess
from pathlib import Path

parser = argparse.ArgumentParser()
parser.add_argument('--disc', required=True)
parser.add_argument('--reuse-phase-results', action='store_true')
args = parser.parse_args()
out = Path('results/key-timing')
out.mkdir(parents=True, exist_ok=True)
disc = Path(args.disc)
original_hash = hashlib.sha256(disc.read_bytes()).hexdigest()

def memory(name):
    return (out / (name + '.ram')).read_bytes()

def state(ram):
    return (ram[0x8c], ram[0x87])  # TYPE, QQ11: ship and current view

def scene(name, keys, frames, touch=True, image=disc, write=False):
    stem = out / name
    command = ['build-touch-api/harness', '-disc', str(image), '-autoboot',
               '-keys', keys, '-touch-keys' if touch else '-web-keys',
               '-cycles', str(frames * 40000), '-fake-time',
               '-memory-out', str(stem) + '.ram', '-ppm', str(stem) + '.ppm']
    if write:
        command.append('-write-disc')
    result = subprocess.run(command, capture_output=True, check=True)
    stem.with_suffix('.log').write_bytes(result.stdout + result.stderr)
    return memory(name)

def phase_test(phase):
    name = 'api-' + str(phase)
    ram = memory(name) if args.reuse_phase_results else scene(name, f'{phase}:N', phase + 120)
    return dict(phase=phase, state=state(ram))

with concurrent.futures.ThreadPoolExecutor(max_workers=4) as pool:
    rows = list(pool.map(phase_test, range(1500, 1700)))
assert all(row['state'] == (19, 0) for row in rows)
print('PASS: actual touchscreen API accepted 200/200 N phases; Krait still waiting', flush=True)
assert any(state(scene('web-short-' + str(p), f'{p}:N', p + 120, False)) == (11, 0)
           for p in range(1500, 1510))
print('PASS: unchanged web three-frame tap still reproduces the missed input', flush=True)

flight = scene('flight', '1500:N,1800:SPACE,2000:F0', 2500)
assert flight[0x8e] == 0 and flight[0x87] == 0  # QQ12 undocked; forward view
print('PASS: N, SPACE and F0 reach flight', flush=True)

private_disc = out / 'commander-test.ssd'
shutil.copyfile(disc, private_disc)
for name, choice in [('commander-save', 2), ('commander-load', 1)]:
    ram = scene(name, f'1000:Y,1200:{choice},1400:A,1420:A,1440:RETURN,1600:0',
                2500, image=private_disc, write=True)
    assert state(ram) == (19, 0) and ram[0x8e] == 255
    data = private_disc.read_bytes()
    entries = [data[pos:pos+8] for pos in range(8, 8 + data[261], 8)]
    assert entries.count(b'AA     E') == 1, entries
    print(f'PASS: {name} of E.AA returns to Krait; fresh boot between operations', flush=True)

assert hashlib.sha256(disc.read_bytes()).hexdigest() == original_hash
(out / 'api-scene.json').write_text(json.dumps(dict(
    disc_sha256=original_hash, reused_phase_dumps=args.reuse_phase_results,
    phases=rows, flight=True, repeated_name_save_reload=True), indent=2) + '\n')
