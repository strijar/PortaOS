#!/usr/bin/env python3
"""Convert the two checked-in plain LVGL exports; no LVGL runtime required.

Only this fixed ASCII + degree, 4-bpp, no-kerning layout is supported.
Reject different exports rather than silently guessing their encoding.
"""
import re
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def convert(size):
    source = ROOT / f"fonts/jetbrains_{size}.c"
    text = source.read_text()
    assert '.bpp = 4,' in text and '.bitmap_format = 0,' in text
    assert '.kern_dsc = NULL,' in text
    cmaps = re.findall(r'\.range_start = (\d+), .range_length = (\d+), .glyph_id_start = (\d+)', text)
    assert cmaps == [('32', '95', '1'), ('176', '1', '96')]
    assert text.count('.type = LV_FONT_FMT_TXT_CMAP_FORMAT0_TINY') == 2
    raw = re.search(r'glyph_bitmap\[\] = \{(.*?)\n\};', text, re.S)[1]
    raw = re.sub(r'/\*.*?\*/', '', raw, flags=re.S)
    bitmap = [int(x, 16) for x in re.findall(r'0x[0-9a-fA-F]+', raw)]
    descriptions = re.search(r'glyph_dsc\[\] = \{(.*?)\n\};', text, re.S)[1]
    keys = ('bitmap_index', 'adv_w', 'box_w', 'box_h', 'ofs_x', 'ofs_y')
    glyphs = []
    for block in re.findall(r'\{([^}]+)\}', descriptions):
        fields = dict((k, int(v)) for k, v in re.findall(r'\.(\w+) = (-?\d+)', block))
        assert set(fields) == set(keys)
        glyphs.append(tuple(fields[k] for k in keys))
    assert len(glyphs) == 97
    for i, g in enumerate(glyphs):
        end = glyphs[i + 1][0] if i + 1 < len(glyphs) else len(bitmap)
        # Odd widths cross byte boundaries between rows: native stride = 0.
        assert end - g[0] == (g[2] * g[3] + 1) // 2
    height = int(re.search(r'\.line_height = (\d+)', text)[1])
    baseline = int(re.search(r'\.base_line = (\d+)', text)[1])
    lines = [f'// Generated from jetbrains_{size}.c by tools/convert_fonts.py.',
             '// Original export and provenance are retained in fonts/.',
             '#include "fonts.hpp"', '', 'namespace {', '',
             '// clang-format off', 'const uint8_t bitmap[] = {']
    for i in range(0, len(bitmap), 16):
        lines.append('    ' + ', '.join(f'0x{x:02x}' for x in bitmap[i:i+16]) + ',')
    lines += ['};', '', 'const lacon::BitmapGlyph glyphs[] = {']
    lines += ['    { ' + ', '.join(map(str, g)) + ' },' for g in glyphs]
    lines += ['};', '', 'const lacon::FontCmap cmaps[] = {',
              '    {32, 95, 1, nullptr, nullptr, 0, lacon::FontCmapType::Format0Tiny},',
              '    {176, 1, 96, nullptr, nullptr, 0, lacon::FontCmapType::Format0Tiny},',
              '};', '// clang-format on', '', '}', '', 'namespace portaos {', '',
              f'const lacon::BitmapFontData jetbrains_{size} {{',
              '    bitmap, sizeof(bitmap), glyphs, 97, cmaps, 2, nullptr, nullptr,',
              f'    0, 4, lacon::FontBitmapFormat::Plain, 0, {height}, {baseline}',
              '};', '', '}', '']
    (ROOT / f'fonts/jetbrains_{size}.cpp').write_text('\n'.join(lines))


if __name__ == '__main__':
    for size in (12, 16):
        convert(size)
