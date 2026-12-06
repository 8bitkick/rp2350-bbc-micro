"""Run real Solid Elite disk-menu save/load with bounded host memory.

Usage: python3 tests/beeb_bank_switch/commander_roundtrip.py ELF ORIGINAL_SSD
ELF must enable BEEBJIT_TEST_ALLOC_LIMIT and the production bank options.
Only temporary copies of ORIGINAL_SSD are written. The limits are a pressure
model, not a complete simulation of the Presto heap and peripheral allocations.
"""
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

root = Path(__file__).resolve().parents[2]
(root / 'host-results').mkdir(exist_ok=True)
elf, original = map(lambda p: Path(p).resolve(), sys.argv[1:])
with tempfile.TemporaryDirectory(prefix="commander-", dir=root / "host-results") as tmp:
    tmp = Path(tmp)
    images = []
    memories = []
    for bounded in (False, True):
        stem = "bounded" if bounded else "unrestricted"
        disc = tmp / (stem + ".ssd")
        shutil.copyfile(original, disc)
        for operation, choice, expected in (("save", "2", "d9eaeb85"),
                                            ("load", "1", "17cb658d")):
            memory = tmp / (stem + "-" + operation + ".ram")
            args = ["sh", "src/machines/beeb/harness/run_qemu.sh", "-jit",
                    "-write-disc", "-disc", str(disc.relative_to(root)),
                    "-autoboot", "-keys", f"1000:Y,1200:{choice},1400:RETURN,1600:0",
                    "-cycles", "100000000", "-frame-crc", "-memory-out",
                    str(memory.relative_to(root))]
            if bounded:
                args += ["-big-limit", "2494768", "-small-limit", "130000"]
            result = subprocess.run(args, cwd=root, env=dict(os.environ, ELF=str(elf)),
                                    text=True, stdout=subprocess.PIPE,
                                    stderr=subprocess.STDOUT, timeout=600)
            assert result.returncode == 0, result.stdout
            assert "BAILING" not in result.stdout, result.stdout
            assert f"frame hash over 2501 frames: {expected}" in result.stdout, result.stdout
            if operation == "load":
                memories.append(memory.read_bytes())
        data = disc.read_bytes()
        names = [chr(data[i + 7] & 127) + "." + data[i:i + 7].decode().rstrip()
                 for i in range(8, data[261] + 1, 8)]
        assert "E.JAMESON" in names, names
        images.append(data)
    assert images[0] == images[1], "saved SSD differs under memory pressure"
    assert memories[0] == memories[1], "reloaded commander/machine memory differs"
print("PASS: complete JAMESON save, fresh boot/load, SSD bytes and 64 KB memory")
