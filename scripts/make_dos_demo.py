#!/usr/bin/env python3
"""Create a tiny 8086 DOS .COM smoke-test program for KIX DOSBox Lite."""
from pathlib import Path
import sys

output = Path(sys.argv[1])
# mov ah,09h ; mov dx,0110h ; int 21h ; mov ax,4C00h ; int 21h
code = bytes((0xB4,0x09,0xBA,0x10,0x01,0xCD,0x21,0xB8,0x00,0x4C,0xCD,0x21))
output.write_bytes(code+b"\x90"*4+b"Hello from DOSBox Lite!\r\n$")
print(f"Created {output}")
