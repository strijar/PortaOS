from pathlib import Path
import subprocess
import sys
import tempfile
from app_pack import pack

with tempfile.TemporaryDirectory(prefix='portaos-load-test-') as name:
    root = Path(name)
    (root / 'code.bin').write_bytes(bytes(range(256)) * 3)
    (root / 'data.bin').write_bytes(b'Hello segmented app' * 23)
    manifest = dict(entry=0x100020d9, stack_begin=0x10089000, stack_end=0x1008a000,
                    segments=[dict(file='code.bin', address=0x100020d8, memory_size=1024, flags=1),
                              dict(file='data.bin', address=0x20008000, memory_size=1024),
                              dict(address=0x2000c000, memory_size=16384)])
    candidate = root / 'fixture.app'
    candidate.write_bytes(pack(manifest, root, 0x100020d8))
    subprocess.run([sys.argv[1], str(candidate)], check=True)
