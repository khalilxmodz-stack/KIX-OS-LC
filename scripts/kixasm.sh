#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
if [[ $# -ne 2 ]]; then
    echo "Usage: scripts/kixasm.sh source.S output.KX" >&2
    exit 2
fi

SOURCE="$1"
OUTPUT="$2"
if [[ ! -f "$SOURCE" ]]; then
    echo "Assembly source not found: $SOURCE" >&2
    exit 2
fi

BUILD_DIR="$(mktemp -d)"
trap 'rm -rf "$BUILD_DIR"' EXIT
command -v as >/dev/null 2>&1 || { echo "GNU assembler (as) is required." >&2; exit 1; }
command -v ld >/dev/null 2>&1 || { echo "GNU ld is required." >&2; exit 1; }
command -v objcopy >/dev/null 2>&1 || { echo "objcopy is required." >&2; exit 1; }
command -v nm >/dev/null 2>&1 || { echo "nm is required." >&2; exit 1; }

as --32 -o "$BUILD_DIR/program.o" "$SOURCE"
ld -m elf_i386 -T "$ROOT_DIR/scripts/program.ld" -nostdlib \
    -o "$BUILD_DIR/program.elf" "$BUILD_DIR/program.o"
objcopy -O binary --only-section=.text --only-section=.rodata \
    --only-section=.data "$BUILD_DIR/program.elf" "$BUILD_DIR/payload.bin"
nm -n "$BUILD_DIR/program.elf" > "$BUILD_DIR/symbols.txt"
python3 "$ROOT_DIR/scripts/pack_program.py" \
    "$BUILD_DIR/payload.bin" "$BUILD_DIR/symbols.txt" "$OUTPUT"
