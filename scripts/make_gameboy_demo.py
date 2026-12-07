#!/usr/bin/env python3
"""Create a 32 KiB monochrome ROM with a visible alternating-tile pattern."""
from pathlib import Path
import sys

if len(sys.argv) != 2:
    raise SystemExit("usage: make_gameboy_demo.py OUTPUT.GB")

rom = bytearray(0x8000)
program = bytes((
    0x21, 0x00, 0x80,       # LD HL,$8000
    0x06, 0x10,             # LD B,$10
    0x3E, 0xAA,             # LD A,$AA
    0x22, 0x2F, 0x05,       # LD (HL+),A / CPL / DEC B
    0x20, 0xFB,             # JR NZ, tile zero loop
    0x21, 0x10, 0x80,       # LD HL,$8010
    0x06, 0x10,             # LD B,$10
    0x3E, 0xFF,             # LD A,$FF
    0x22, 0x05, 0x20, 0xFC, # fill tile one, relative branch -4
    0x3E, 0xE4,             # BGP: map four pixel values to four shades
    0xEA, 0x47, 0xFF,       # LD ($FF47),A
    0x21, 0x00, 0x98,       # LD HL,$9800
    0x0E, 0x04,             # four 256-byte tile-map pages
    0x06, 0x00,             # page: LD B,$00 (256 iterations)
    0x3E, 0x00,             # LD A,$00
    0x22, 0xEE, 0x01,       # map: write alternating tile 0 and tile 1
    0x05, 0x20, 0xFA,       # DEC B / JR NZ,map
    0x0D, 0x20, 0xF3,       # DEC C / JR NZ,page
    0xC3, 0x2E, 0x01,       # JP $012E (stable idle loop)
))
rom[0x100:0x100 + len(program)] = program
rom[0x134:0x13B] = b"KIXDEMO"
rom[0x143] = 0x00
rom[0x146] = 0x00
rom[0x147] = 0x00
rom[0x148] = 0x00
rom[0x149] = 0x00
checksum = 0
for value in rom[0x134:0x14D]:
    checksum = (checksum - value - 1) & 0xFF
rom[0x14D] = checksum
rom[0x14E:0x150] = b"\x00\x00"
Path(sys.argv[1]).write_bytes(rom)
print(f"Created 32 KiB visual test ROM: {sys.argv[1]}")
