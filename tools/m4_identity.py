#!/usr/bin/env python3
"""Bind the M0 firmware build to the resident M4 build without a dependency cycle."""
import sys
from pathlib import Path
from kernel_exports import Elf
identity = Elf(sys.argv[1]).build_id()
Path(sys.argv[2]).write_text('#pragma once\n#include <cstdint>\n'
    'constexpr uint8_t expected_m4_build_id[20] = {' + ','.join(map(str, identity)) + '};\n')
