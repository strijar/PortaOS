#!/usr/bin/env python3
"""Host checks for headerless XIP image validation, not hardware emulation."""
import struct
import unittest
from check_xip import check, FLASH_BASE, FLASH_SIZE, VECTOR_SIZE
from dfu import pack


def image(size=VECTOR_SIZE + 4):
    return bytearray(struct.pack("<80I", 0x1008A000, *([FLASH_BASE + VECTOR_SIZE + 1] * 79))).ljust(size, b'\xff')


class XipTests(unittest.TestCase):
    def test_sizes(self):
        check(image())
        check(image(FLASH_SIZE))
        for size in (0, 8, VECTOR_SIZE, VECTOR_SIZE + 5, FLASH_SIZE + 4):
            with self.subTest(size=size), self.assertRaises(ValueError):
                check(image()[:size] if size < VECTOR_SIZE + 4 else image(size))

    def test_stack_and_every_vector(self):
        for value in (0x10080000, 0x10089FFC, 0x1008A008):
            payload = image()
            struct.pack_into('<I', payload, 0, value)
            with self.assertRaises(ValueError):
                check(payload)
        for index in range(1, 80):
            for value in (0, 0x141, FLASH_BASE + 1, FLASH_BASE + VECTOR_SIZE,
                          FLASH_BASE + VECTOR_SIZE + 5, 0x80000141):
                payload = image()
                struct.pack_into('<I', payload, index * 4, value)
                with self.subTest(index=index, value=value), self.assertRaises(ValueError):
                    check(payload)

    def test_ram_dfu_is_not_xip(self):
        payload = image()
        with self.assertRaises(ValueError):
            pack(payload)
        struct.pack_into('<I', payload, 4, VECTOR_SIZE + 1)
        with self.assertRaises(ValueError):
            check(payload)
        with self.assertRaises(ValueError):
            check(pack(payload))


if __name__ == '__main__':
    unittest.main()
