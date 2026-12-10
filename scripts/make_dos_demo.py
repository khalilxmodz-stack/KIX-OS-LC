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
    extra=bytes((0x06,0x07,0x0E,0x16,0x17,0x1E,0x1F,0xB0,0x80,0x98,0x99,0x9E,0x9F,0xD7))
    arithmetic=bytes((0xB0,0x07,0xB3,0x03,0xF6,0xE3,0xF6,0xF3,
                      0xB8,0x03,0x00,0xD1,0xE0,0xB8,0xFE,0xFF,
                      0xBB,0x03,0x00,0xF7,0xEB,0xD1,0xF8))
    code[5:5]=extra
    shift=len(extra)
    code[14+shift:14+shift]=arithmetic
    total_shift=shift+len(arithmetic)
    pos=len(code)
    code[15+total_shift]=pos&255;code[16+total_shift]=(pos>>8)&255
    n=len(msg)-1;code[25+total_shift]=n&255;code[26+total_shift]=(n>>8)&255
    code[28+total_shift]=pos&255;code[29+total_shift]=(pos>>8)&255
    feature.write_bytes(bytes(code)+msg)
    print(f"Created {feature}")
if len(sys.argv) > 3:
    exe = Path(sys.argv[3])
    # Tiny MZ program: switch to BIOS Mode 13h, draw a horizontal pixel line,
    # then return to DOS. The fixture validates both the MZ loader and INT 10h.
    code = bytes((
        0xB8, 0x13, 0x00,       # mov ax, 0013h
        0xCD, 0x10,             # int 10h: set video mode 13h
        0xB8, 0x0C, 0x0C,       # mov ax, 0C0Ch (BIOS set pixel, colour 0Ch)
        0xBB, 0x00, 0x00,       # mov bx, 0 (video page)
        0xB9, 0x00, 0x00,       # mov cx, 0
        0xBA, 0x64, 0x00,       # mov dx, 100
        0xCD, 0x10,             # pixel:
        0x41,                   # inc cx
        0x81, 0xF9, 0x40, 0x01, # cmp cx, 320
        0x72, 0xF7,             # jb pixel
        0xB8, 0x00, 0x4C,       # mov ax, 4C00h
        0xCD, 0x21,             # int 21h
    ))
    total = 32 + len(code)
    header = bytearray(32)
    header[:2] = b"MZ"
    import struct
    struct.pack_into("<13H", header, 2,
                     total & 0x1FF, (total + 511) // 512, 0, 2,
                     0, 0xFFFF, 0, 0xFFFE, 0, 0, 0, 28, 0)
    exe.write_bytes(header + code)
    print(f"Created BIOS graphics fixture {exe}")
print(f"Created {out}")

if len(sys.argv) > 4:
    fileio = Path(sys.argv[4])
    code = bytearray()
    labels = {}
    rel8 = []
    abs16 = []
    def op(*values):
        code.extend(values)
    def mov_dx(name):
        op(0xBA, 0x00, 0x00)
        abs16.append((len(code) - 2, name))
    def branch(opcode, name):
        op(opcode, 0x00)
        rel8.append((len(code) - 1, name))
    op(0xB8, 0x00, 0x3D)
    mov_dx("filename")
    op(0xCD, 0x21)
    branch(0x72, "failed")
    op(0x89, 0xC3, 0xB4, 0x3F, 0xB9, 0x04, 0x00)
    mov_dx("buffer")
    op(0xCD, 0x21)
    branch(0x72, "failed")
    op(0x3D, 0x04, 0x00)
    branch(0x75, "failed")
    op(0xB4, 0x3E, 0xCD, 0x21)
    branch(0x72, "failed")
    mov_dx("success")
    op(0xB4, 0x09, 0xCD, 0x21, 0xB8, 0x00, 0x4C, 0xCD, 0x21)
    labels["failed"] = len(code)
    mov_dx("failure")
    op(0xB4, 0x09, 0xCD, 0x21, 0xB8, 0x01, 0x4C, 0xCD, 0x21)
    labels["filename"] = len(code)
    code.extend(b"HELLO.COM\0")
    labels["buffer"] = len(code)
    code.extend(b"\0\0\0\0")
    labels["success"] = len(code)
    code.extend(b"DOS FILE READ PASS\r\n$")
    labels["failure"] = len(code)
    code.extend(b"DOS FILE READ FAIL\r\n$")
    for at, name in abs16:
        code[at:at + 2] = (0x100 + labels[name]).to_bytes(2, "little")
    for at, name in rel8:
        delta = labels[name] - (at + 1)
        if not -128 <= delta <= 127:
            raise SystemExit("FILEIO.COM branch is out of range")
        code[at] = delta & 0xFF
    fileio.write_bytes(code)
    print(f"Created {fileio}")
