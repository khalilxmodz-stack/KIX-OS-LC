#!/usr/bin/env python3
import re
import struct
import sys
from pathlib import Path

if len(sys.argv) != 4:
    raise SystemExit("usage: pack_program.py payload.bin symbols.txt output.KX")
payload_path, symbols_path, output_path = map(Path, sys.argv[1:])
payload = payload_path.read_bytes()
symbols = {}
for line in symbols_path.read_text(encoding="utf-8").splitlines():
    match = re.match(r"^([0-9A-Fa-f]+)\s+\S\s+(\S+)$", line.strip())
    if match:
        symbols[match.group(2)] = int(match.group(1), 16)
required = ("__kix_base", "__kix_bss_end", "__kix_data_start", "_start")
missing = [name for name in required if name not in symbols]
if missing:
    raise SystemExit("missing linker symbols: " + ", ".join(missing))
base = symbols["__kix_base"]
entry = symbols["_start"]
memory_size = max(len(payload), symbols["__kix_bss_end"] - base)
entry_offset = entry - base
if not payload or entry_offset < 0 or entry_offset >= len(payload):
    raise SystemExit("invalid executable entry")
if memory_size < len(payload) or memory_size > 4 * 1024 * 1024:
    raise SystemExit("program exceeds KIX reserved program memory")
writable_offset = symbols["__kix_data_start"] - base
if writable_offset < 0 or writable_offset > memory_size or writable_offset % 4096:
    raise SystemExit("invalid writable data segment alignment")
header = struct.pack("<4sIIIIII", b"KX32", 2, len(payload),
                     memory_size, entry_offset, 1, writable_offset)
output_path.write_bytes(header + payload)
print(f"Created {output_path}: file={len(payload)} bytes, memory={memory_size} bytes, writable offset={writable_offset}")
