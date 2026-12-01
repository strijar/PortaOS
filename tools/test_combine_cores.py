import struct
import unittest
from combine_cores import combine


class Images(unittest.TestCase):
    def test_boundaries(self):
        boot = struct.pack('<80I', 0x1008a000, *([0x14000141] * 79)) + bytes(4)
        gui = struct.pack('<48I', 0x20008000, *([0x140040c1] * 47)) + bytes(4)
        result = combine(boot, gui)
        self.assertEqual(result[0x4000:], gui)
        for bad in (gui[:192], gui[:-1], struct.pack('<I', 0x20010000) + gui[4:],
                    gui[:4] + struct.pack('<I', 0x14000001) + gui[8:]):
            with self.assertRaises(ValueError):
                combine(boot, bad)
        with self.assertRaises(ValueError):
            combine(boot + bytes(0x4000), gui)


if __name__ == '__main__':
    unittest.main()
