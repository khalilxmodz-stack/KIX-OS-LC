#!/usr/bin/env python3
"""Create small 8086 .COM fixtures for KIX DOSBox Lite tests."""
from pathlib import Path
import sys
out=Path(sys.argv[1])
hello=bytes((0xB4,0x09,0xBA,0x10,0x01,0xCD,0x21,0xB8,0x00,0x4C,0xCD,0x21))
out.write_bytes(hello+b"\x90"*4+b"Hello from DOSBox Lite!\r\n$")
if len(sys.argv)>2:
    feature=Path(sys.argv[2])
    msg=b"KIX DOS EXTENDED PASS\r\n$"
    code=bytearray((0xB8,0,0,0x8E,0xD8,0xB9,3,0,0xBB,0,0,0x43,0xE2,0xFD,0xBA,0,0,0xB4,9,0xCD,0x21,0xBB,1,0,0xB9,0,0,0xBA,0,0,0xB4,0x40,0xCD,0x21,0xB8,0,0x4C,0xCD,0x21))
    pos=len(code)
    code[15]=pos&255;code[16]=(pos>>8)&255
    n=len(msg)-1;code[25]=n&255;code[26]=(n>>8)&255
    code[28]=pos&255;code[29]=(pos>>8)&255
    feature.write_bytes(bytes(code)+msg)
    print(f"Created {feature}")
print(f"Created {out}")
