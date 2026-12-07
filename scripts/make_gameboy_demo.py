#!/usr/bin/env python3
"""Build an original, playable 32 KiB KIX DASH homebrew Game Boy ROM."""
from pathlib import Path
import sys


class Assembler:
    def __init__(self):
        self.code = bytearray()
        self.labels = {}
        self.fixups = []

    def emit(self, *values):
        self.code.extend(value & 0xFF for value in values)

    def label(self, name):
        if name in self.labels:
            raise ValueError(f"duplicate label: {name}")
        self.labels[name] = len(self.code)

    def jr(self, opcode, name):
        self.emit(opcode, 0)
        self.fixups.append((len(self.code) - 1, name, "relative"))

    def absolute(self, opcode, name):
        self.emit(opcode, 0, 0)
        self.fixups.append((len(self.code) - 2, name, "absolute"))

    def finish(self, origin=0x0100):
        output = bytearray(self.code)
        for position, name, kind in self.fixups:
            if name not in self.labels:
                raise ValueError(f"undefined label: {name}")
            target = self.labels[name]
            if kind == "relative":
                displacement = target - (position + 1)
                if not -128 <= displacement <= 127:
                    raise ValueError(f"JR target out of range: {name} ({displacement})")
                output[position] = displacement & 0xFF
            else:
                address = origin + target
                output[position] = address & 0xFF
                output[position + 1] = (address >> 8) & 0xFF
        return bytes(output)


def build_rom():
    asm = Assembler()

    # Disable the LCD while VRAM and the tile map are initialized.
    asm.emit(0x3E, 0x00, 0xEA, 0x40, 0xFF)  # LD A,0 / LD (LCDC),A
    asm.emit(0x3E, 0xE4, 0xEA, 0x47, 0xFF)  # BGP: four distinct shades

    # Tile 0: empty background.
    asm.emit(0x21, 0x00, 0x80, 0x06, 0x10, 0x3E, 0x00)
    asm.label("ZERO_TILE")
    asm.emit(0x22, 0x05)                   # LD (HL+),A / DEC B
    asm.jr(0x20, "ZERO_TILE")              # JR NZ

    # Tile 1: solid goal/wall tile.
    asm.emit(0x21, 0x10, 0x80, 0x06, 0x10, 0x3E, 0xFF)
    asm.label("SOLID_TILE")
    asm.emit(0x22, 0x05)
    asm.jr(0x20, "SOLID_TILE")

    # Tile 2: a small running character.
    asm.emit(0x21, 0x20, 0x80)
    for value in (0x18, 0x00, 0x3C, 0x00, 0x7E, 0x00, 0xDB, 0x00,
                  0xFF, 0x00, 0x24, 0x00, 0x24, 0x00, 0x00, 0x00):
        asm.emit(0x3E, value, 0x22)

    # Tile 3: a distinct goal-complete symbol.
    asm.emit(0x21, 0x30, 0x80)
    for value in (0x18, 0x18, 0x3C, 0x3C, 0x7E, 0x7E, 0xDB, 0xDB,
                  0xFF, 0xFF, 0x7E, 0x7E, 0x3C, 0x3C, 0x18, 0x18):
        asm.emit(0x3E, value, 0x22)

    # Clear the 32x32 background map (4 x 256 entries).
    asm.emit(0x21, 0x00, 0x98, 0x0E, 0x04)  # HL=9800, C=4 pages
    asm.label("MAP_PAGE")
    asm.emit(0x06, 0x00, 0x3E, 0x00)        # B=256 entries, A=empty tile
    asm.label("MAP_CELL")
    asm.emit(0x22, 0x05)
    asm.jr(0x20, "MAP_CELL")
    asm.emit(0x0D)                         # DEC C
    asm.jr(0x20, "MAP_PAGE")

    # A short horizontal course on tile row 8: walls at both ends,
    # a goal at column 18, and the player at column 1.
    asm.emit(0x3E, 0x01, 0xEA, 0x00, 0x99)  # left wall
    asm.emit(0xEA, 0x13, 0x99)              # right wall
    asm.emit(0xEA, 0x12, 0x99)              # goal tile
    asm.emit(0x3E, 0x02, 0xEA, 0x01, 0x99)  # player tile

    # WRAM: C000 = player X, C001 = win flag.
    asm.emit(0x3E, 0x01, 0xEA, 0x00, 0xC0)
    asm.emit(0x3E, 0x00, 0xEA, 0x01, 0xC0)

    # Select the D-pad in JOYP and turn the LCD/background back on.
    asm.emit(0x3E, 0x20, 0xEA, 0x00, 0xFF)
    asm.emit(0x3E, 0x91, 0xEA, 0x40, 0xFF)

    # Main loop. D-pad Right advances one tile; Left moves back.
    # The ROM waits for each key to be released, so one press = one step.
    asm.label("GAME_LOOP")
    asm.emit(0xFA, 0x01, 0xC0, 0xFE, 0x01)  # if win flag == 1, idle forever
    asm.jr(0x28, "WIN_IDLE")
    asm.emit(0xFA, 0x00, 0xFF, 0xE6, 0x01, 0xFE, 0x00)
    asm.jr(0x20, "CHECK_LEFT")             # no Right press
    asm.emit(0xFA, 0x00, 0xC0, 0xFE, 0x12)
    asm.jr(0x28, "WAIT_RIGHT")             # already at goal
    asm.emit(0x3C, 0xEA, 0x00, 0xC0)       # INC A; store X
    asm.absolute(0xCD, "DRAW_RIGHT")
    asm.label("WAIT_RIGHT")
    asm.emit(0xFA, 0x00, 0xFF, 0xE6, 0x01, 0xFE, 0x00)
    asm.jr(0x28, "WAIT_RIGHT")             # wait until Right is released

    asm.label("CHECK_LEFT")
    asm.emit(0xFA, 0x00, 0xFF, 0xE6, 0x02, 0xFE, 0x00)
    asm.jr(0x20, "GAME_LOOP")              # no Left press
    asm.emit(0xFA, 0x00, 0xC0, 0xFE, 0x01)
    asm.jr(0x28, "WAIT_LEFT")              # already at start
    asm.emit(0x3D, 0xEA, 0x00, 0xC0)       # DEC A; store X
    asm.absolute(0xCD, "DRAW_LEFT")
    asm.label("WAIT_LEFT")
    asm.emit(0xFA, 0x00, 0xFF, 0xE6, 0x02, 0xFE, 0x00)
    asm.jr(0x28, "WAIT_LEFT")
    asm.absolute(0xC3, "GAME_LOOP")

    asm.label("WIN_IDLE")
    asm.absolute(0xC3, "WIN_IDLE")

    # Right: clear old tile at X-1, draw player at X, mark the goal if reached.
    asm.label("DRAW_RIGHT")
    asm.emit(0xFA, 0x00, 0xC0, 0x3D, 0x4F, 0x06, 0x00)
    asm.emit(0x21, 0x00, 0x99, 0x09, 0x3E, 0x00, 0x77)
    asm.emit(0xFA, 0x00, 0xC0, 0x4F, 0x06, 0x00)
    asm.emit(0x21, 0x00, 0x99, 0x09, 0x3E, 0x02, 0x77)
    asm.emit(0xFA, 0x00, 0xC0, 0xFE, 0x12)
    asm.jr(0x20, "DRAW_RIGHT_DONE")
    asm.emit(0x3E, 0x03, 0x77, 0x3E, 0x01, 0xEA, 0x01, 0xC0)
    asm.label("DRAW_RIGHT_DONE")
    asm.emit(0xC9)

    # Left: clear old tile at X+1 and draw the player at X.
    asm.label("DRAW_LEFT")
    asm.emit(0xFA, 0x00, 0xC0, 0x3C, 0x4F, 0x06, 0x00)
    asm.emit(0x21, 0x00, 0x99, 0x09, 0x3E, 0x00, 0x77)
    asm.emit(0xFA, 0x00, 0xC0, 0x4F, 0x06, 0x00)
    asm.emit(0x21, 0x00, 0x99, 0x09, 0x3E, 0x02, 0x77)
    asm.emit(0xC9)

    # Standard DMG entry point: jump over the cartridge header to 0150.
    code = asm.finish(origin=0x150)
    if len(code) > 0x300:
        raise ValueError(f"homebrew code is unexpectedly large: {len(code)} bytes")

    rom = bytearray(0x8000)
    rom[0x100:0x103] = bytes((0xC3, 0x50, 0x01))
    rom[0x150:0x150 + len(code)] = code
    # Standard DMG cartridge header/logo. No copyrighted game content is used.
    rom[0x104:0x134] = bytes((
        0xCE,0xED,0x66,0x66,0xCC,0x0D,0x00,0x0B,0x03,0x73,0x00,0x83,
        0x00,0x0C,0x00,0x0D,0x00,0x08,0x11,0x1F,0x88,0x89,0x00,0x0E,
        0xDC,0xCC,0x6E,0xE6,0xDD,0xDD,0xD9,0x99,0xBB,0xBB,0x67,0x63,
        0x6E,0x0E,0xEC,0xCC,0xDD,0xDC,0x99,0x9F,0xBB,0xB9,0x33,0x3E
    ))
    rom[0x134:0x13B] = b"KIXDASH"
    rom[0x143] = 0x00
    rom[0x146] = 0x00
    rom[0x147] = 0x00  # ROM-only cartridge
    rom[0x148] = 0x00  # 32 KiB ROM
    rom[0x149] = 0x00  # no external RAM

    checksum = 0
    for value in rom[0x134:0x14D]:
        checksum = (checksum - value - 1) & 0xFF
    rom[0x14D] = checksum
    global_checksum = sum(rom) - rom[0x14E] - rom[0x14F]
    rom[0x14E] = (global_checksum >> 8) & 0xFF
    rom[0x14F] = global_checksum & 0xFF
    return rom


def main():
    if len(sys.argv) != 2:
        raise SystemExit("usage: make_gameboy_demo.py OUTPUT.GB")
    output = Path(sys.argv[1])
    output.parent.mkdir(parents=True, exist_ok=True)
    rom = build_rom()
    output.write_bytes(rom)
    print(f"Created original playable KIX DASH Game Boy homebrew ROM: {output} ({len(rom)} bytes)")


if __name__ == "__main__":
    main()
