#!/usr/bin/env python3
"""Create a tiny, deterministic 32 KiB ROM for KIX Boy's MBC0 smoke test."""
from pathlib import Path
import sys

if len(sys.argv) != 2:
    raise SystemExit("usage: make_gameboy_demo.py OUTPUT.GB")

rom = bytearray(0x8000)
program = bytes((
    0x21, 0x00, 0x80,       # LD HL,$8000
    0x06, 0x10,             # LD B,$10
    0x3E, 0xAA,             # LD A,$AA
    0x22,                   # LD (HL+),A
    0x2F,                   # CPL
    0x05,                   # DEC B
    0x20, 0xFB,             # JR NZ,-5
    0x21, 0x00, 0x98,       # LD HL,$9800
    0x36, 0x00,             # LD (HL),$00
    0xC3, 0x11, 0x01,       # JP $0111 (stable idle loop)
))
rom[0x100:0x100 + len(program)] = program
rom[0x134:0x13B] = b"KIXDEMO"
rom[0x143] = 0x00           # Original monochrome Game Boy mode
rom[0x146] = 0x00           # No Super Game Boy features
rom[0x147] = 0x00           # ROM-only cartridge (MBC0)
rom[0x148] = 0x00           # 32 KiB ROM
rom[0x149] = 0x00           # No cartridge RAM
checksum = 0
for value in rom[0x134:0x14D]:
    checksum = (checksum - value - 1) & 0xFF
rom[0x14D] = checksum
rom[0x14E:0x150] = b"\x00\x00"
Path(sys.argv[1]).write_bytes(rom)
print(f"Created 32 KiB ROM: {sys.argv[1]}")
