from pathlib import Path
import subprocess
import sys
import tempfile
from app_pack import pack

with tempfile.TemporaryDirectory(prefix='portaos-load-test-') as name:
    root = Path(name)
    (root / 'code.bin').write_bytes(bytes(range(256)) * 3)
    (root / 'data.bin').write_bytes(b'Hello segmented app' * 23)
    manifest = dict(entry=0x20008001, stack_begin=0x2000d000, stack_end=0x2000e000,
                    segments=[dict(file='code.bin', address=0x20008000, memory_size=1024, flags=1),
                              dict(file='data.bin', address=0x2000a000, memory_size=1024),
                              dict(address=0x2000c000, memory_size=4096)])
    candidate = root / 'fixture.app'
    candidate.write_bytes(pack(manifest, root, 0x20008000))
    subprocess.run([sys.argv[1], str(candidate)], check=True)
    subprocess.run([sys.argv[1], str(candidate), "fast"], check=True)
    manifest.update(dsp_entry=0x10000001, dsp_stack_begin=0x10088000, dsp_stack_end=0x1008a000)
    manifest['segments'] += [dict(file='code.bin', address=0x10000000, memory_size=1024, flags=3),
                             dict(address=0x10080000, memory_size=2048, flags=2)]
    candidate.write_bytes(pack(manifest, root, 0x20008000))
    subprocess.run([sys.argv[1], str(candidate)], check=True)
    subprocess.run([sys.argv[1], str(candidate), "fast"], check=True)

    damaged = bytearray(candidate.read_bytes())
    damaged[36] ^= 1  # Fast mode deliberately ignores payload CRC.
    candidate.write_bytes(damaged)
    subprocess.run([sys.argv[1], str(candidate), "fast"], check=True)
