"""Boundary tests for the ROM download envelope; no device access."""
import struct
import unittest
import zlib

from dfu import pack


def payload(size):
    result = bytearray(size)
    struct.pack_into("<II", result, 0, 0x1008A000, 321)
    return result


class DfuTests(unittest.TestCase):
    def test_block_boundaries_and_crc(self):
        for size in (322, 511, 512, 513, 97791, 97792, 98303):
            with self.subTest(size=size):
                data = payload(size)
                image = pack(data)
                blocks = size // 512 + 1
                self.assertEqual(image[:4], b"\xda\xff" + struct.pack("<H", blocks))
                self.assertEqual(image[4:16], b"\xff" * 12)
                self.assertEqual(image[16:16 + size], data)
                self.assertEqual(image[16 + size:-16], b"\xff" * (blocks * 512 - size))
                self.assertEqual(len(image), blocks * 512 + 32)
                self.assertEqual(image[-16:-4], struct.pack("<HHHH3sB", 0, 12, 0x1fc9, 0x100, b"UFD", 16))
                self.assertEqual(struct.unpack("<I", image[-4:])[0], zlib.crc32(image[:-4]) ^ 0xffffffff)

    def test_payload_overflow(self):
        for size in (98304, 98305, 131072):
            with self.assertRaises(ValueError):
                pack(payload(size))

    def test_bad_vectors(self):
        for stack, reset in ((0, 321), (0x1008A004, 321), (0x10080000, 321),
                             (0x10080001, 321), (0x1008A000, 320),
                             (0x1008A000, 1), (0x1008A000, 513)):
            data = payload(512)
            struct.pack_into("<II", data, 0, stack, reset)
            with self.assertRaises(ValueError):
                pack(data)
        with self.assertRaises(ValueError):
            pack(b"123")


if __name__ == "__main__":
    unittest.main()
