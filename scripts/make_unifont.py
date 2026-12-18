#!/usr/bin/env python3
"""Convert GNU Unifont .hex glyphs into the compact KIX Unicode font format."""
from __future__ import annotations

import struct
import sys
from pathlib import Path

if len(sys.argv) != 3:
    raise SystemExit("usage: make_unifont.py /usr/share/unifont/unifont.hex KIXUNI.KXF")

source = Path(sys.argv[1])
target = Path(sys.argv[2])
glyphs: list[tuple[int, bytes, int]] = []

for line_no, raw_line in enumerate(source.read_text(encoding="ascii").splitlines(), 1):
    line = raw_line.strip()
    if not line or ":" not in line:
        continue
    code_text, bitmap_text = line.split(":", 1)
    try:
        codepoint = int(code_text, 16)
        bitmap = bytes.fromhex(bitmap_text)
    except ValueError as exc:
        raise SystemExit(f"{source}:{line_no}: invalid glyph: {exc}") from exc

    # KIX uses a fixed 16x16 cell. Unifont's 8x16 glyphs occupy the left
    # half; 16x16 glyphs retain both bytes of every scanline.
    if codepoint > 0xFFFF or 0xD800 <= codepoint <= 0xDFFF:
        continue
    if len(bitmap) == 16:
        rows = b"".join(bytes((value, 0)) for value in bitmap)
        glyph_width = 8
    elif len(bitmap) == 32:
        rows = bitmap
        glyph_width = 16
    else:
        continue
    if len(rows) != 32:
        continue
    glyphs.append((codepoint, rows, glyph_width))

glyphs.sort(key=lambda item: item[0])
if not glyphs:
    raise SystemExit("no valid Unicode Plane 0 glyphs were found")

# Header: magic, version, count, width, height, map offset, glyph offset,
# bytes per glyph. Each sorted map entry is (Unicode codepoint, glyph index).
header_size = 32
entry_size = 8
map_offset = header_size
glyph_offset = map_offset + len(glyphs) * entry_size
header = struct.pack(
    "<4s7I",
    b"KXUF", 1, len(glyphs), 16, 16,
    map_offset, glyph_offset, 32,
)
mapping = b"".join(struct.pack("<II", cp, index | (0x80000000 if width == 8 else 0)) for index, (cp, bitmap, width) in enumerate(glyphs))
bitmap_data = b"".join(bitmap for _, bitmap, _ in glyphs)
target.parent.mkdir(parents=True, exist_ok=True)
target.write_bytes(header + mapping + bitmap_data)
print(f"Created {target}: {len(glyphs)} Unicode Plane 0 glyphs, 16x16")
