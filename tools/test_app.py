import copy
from pathlib import Path
import struct
import subprocess
import sys
import tempfile
import unittest
import zlib
from app_pack import pack

VALIDATOR = sys.argv.pop(1)
HOT = 0x20008000


class AppTest(unittest.TestCase):
    def test_format(self):
        with tempfile.TemporaryDirectory() as name:
            root = Path(name)
            (root / 'code.bin').write_bytes(b'\x00\xbf\x70\x47')
            manifest = dict(entry=HOT | 1, stack_begin=0x2000d000, stack_end=0x2000e000,
                            segments=[dict(file='code.bin', address=HOT, memory_size=16, flags=1),
                                      dict(address=0x2000a000, memory_size=4096),
                                      dict(address=0x2000c000, memory_size=4096)])
            good = pack(manifest, root, HOT)

            def check(data, expected, hot=HOT, build_id=bytes(20)):
                path = root / 'test.app'
                path.write_bytes(data)
                result = subprocess.run([VALIDATOR, str(path), hex(hot), build_id.hex()], check=False)
                self.assertEqual(result.returncode, expected)

            def changed(offset, value):
                data = bytearray(good)
                struct.pack_into('<I', data, offset, value)
                struct.pack_into('<I', data, 36, 0)
                struct.pack_into('<I', data, 36, zlib.crc32(data))
                return data

            check(good, 0)
            for abi in (0, 1, 2, 3):
                old = bytearray(good)
                struct.pack_into('<I', old, 12, zlib.crc32(struct.pack('<10I', 1, abi, 0x100024c8, 0x10018000,
                                 0x10080000, 0x1008a000, 0x20008000, 0x2000c000, 0x2000c000, 0x20010000) + bytes(20)))
                struct.pack_into('<I', old, 36, 0)
                struct.pack_into('<I', old, 36, zlib.crc32(old))
                check(old, 3)
            bound_id = bytes(range(20))
            bound = pack(manifest, root, HOT, bound_id)
            check(bound, 0, build_id=bound_id)
            check(bound, 3)
            check(bound, 3, build_id=bytes(reversed(range(20))))
            check(good, 3, HOT + 8)  # incompatible layout
            for offset, value, error in [
                (0, 0, 2), (8, 1, 2), (16, 0xffffffff, 2),
                (20, 0, 2), (20, 9, 2), (24, HOT, 2), (24, HOT + 5, 2),
                (28, 0x2000d001, 4), (28, 0x2000dff8, 4), (32, 0x2000d000, 4), (32, 0xffffffff, 4),
                (40, 0, 2), (48, 0xffffffff, 2), (52, 0, 2), (56, 4, 2),
                (44, 0x20000000, 4), (44, 0x14000000, 4), (44, 0x40000000, 4),
                (44, 0x10000000, 4), (44, 0x10080000, 4), (44, 0x2000e000, 4),
                (44, 0x2000f000, 4), (44, HOT - 4, 4), (44, 0xfffffffc, 4), (44, HOT + 1, 4),
                (64, HOT, 4), (64, 0x2000d000, 4), (72, 8193, 4),
                (56, 0, 2), (60, 101, 2), (52, 0xffffffff, 4)]:
                with self.subTest(offset=offset, value=value):
                    check(changed(offset + 12 if offset >= 40 else offset, value), error)
            for index in (36, len(good) - 1):
                data = bytearray(good)
                data[index] ^= 1
                check(data, 5)
            for length in (0, 39, 40, 59, len(good) - 1):
                check(good[:length], 2)
            check(good + b'X', 2)
            # Boundary-valid stack and BSS in every bank; entry needs two file bytes.
            varied = copy.deepcopy(manifest)
            varied['segments'][1]['address'] = 0x10080000
            check(pack(varied, root, HOT), 4)
            (root / 'code.bin').write_bytes(bytes(range(256)) * 17)
            large = copy.deepcopy(manifest)
            large['segments'][0]['memory_size'] = 8192
            check(pack(large, root, HOT), 0)
            large['segments'] = [large['segments'][0]] + [
                dict(address=0x2000a000 + i * 64, memory_size=64) for i in range(7)]
            check(pack(large, root, HOT), 0)
            with self.assertRaises(ValueError):
                pack(dict(manifest, segments=[]), root, HOT)

    def test_dual_core(self):
        with tempfile.TemporaryDirectory() as name:
            root = Path(name)
            (root / 'code.bin').write_bytes(b'\x00\xbf\x70\x47')
            manifest = dict(entry=HOT | 1, stack_begin=0x2000c000, stack_end=0x2000e000,
                            dsp_entry=0x10000001, dsp_stack_begin=0x10088000, dsp_stack_end=0x1008a000,
                            segments=[dict(file='code.bin', address=HOT, memory_size=16, flags=1),
                                      dict(file='code.bin', address=0x10000000, memory_size=16, flags=3),
                                      dict(address=0x10080000, memory_size=2048, flags=2)])

            def check(data, expected):
                path = root / 'dual.app'
                path.write_bytes(pack(data, root, HOT))
                result = subprocess.run([VALIDATOR, str(path), hex(HOT), bytes(20).hex()])
                self.assertEqual(result.returncode, expected)

            check(manifest, 0)
            for field, value, expected in [
                    ('dsp_entry', 0x10000000, 4), ('dsp_entry', 0x10000002, 2),
                    ('dsp_entry', 0x10000005, 2), ('dsp_entry', HOT | 1, 4),
                    ('dsp_stack_begin', 0x10088001, 4), ('dsp_stack_begin', 0x10089ff8, 4),
                    ('dsp_stack_end', 0x1008a008, 4), ('dsp_stack_end', 0x10088000, 4),
                    ('dsp_entry', 0, 2)]:
                with self.subTest(field=field, value=value):
                    check(dict(manifest, **{field: value}), expected)
            absent = dict(manifest, dsp_entry=0, dsp_stack_begin=0, dsp_stack_end=0)
            check(absent, 2)  # M4 segments without M4 metadata.
            for index, field, value, expected in [
                    (0, 'flags', 3, 4), (1, 'flags', 1, 4), (1, 'flags', 2, 2),
                    (1, 'address', 0x14000000, 4), (1, 'address', 0x2000e000, 4),
                    (1, 'memory_size', 0x18004, 4), (2, 'address', 0x10088000, 4),
                    (2, 'address', 0x10000000, 4), (2, 'flags', 0, 4)]:
                with self.subTest(index=index, field=field, value=value):
                    bad = copy.deepcopy(manifest)
                    bad['segments'][index][field] = value
                    check(bad, expected)


if __name__ == '__main__':
    unittest.main()
