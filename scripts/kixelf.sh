#!/usr/bin/env bash
set -euo pipefail
ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
if [[ $# -ne 2 ]]; then
    echo "Usage: scripts/kixelf.sh source.c output.ELF" >&2
    exit 2
fi
SOURCE="$1"
OUTPUT="$2"
EXTENSION="${SOURCE##*.}"
if [[ "${EXTENSION,,}" != "c" ]]; then
    echo "Only C source files are supported: $SOURCE" >&2
    exit 2
fi
BUILD_DIR="$(mktemp -d)"
trap 'rm -rf "$BUILD_DIR"' EXIT
CC="$(command -v gcc)"
LD="${LD:-ld}"
for tool in "$CC" "$LD"; do
    command -v "$tool" >/dev/null 2>&1 || { echo "Missing build tool: $tool" >&2; exit 1; }
done
"$CC" -m32 -std=gnu11 -O2 -Wall -Wextra -Werror \
    -ffreestanding -fno-pic -fno-pie -fno-stack-protector -fno-builtin \
    -fno-unwind-tables -fno-asynchronous-unwind-tables \
    -mno-sse -mno-mmx -msoft-float -I"$ROOT_DIR/include" \
    -x c -c "$SOURCE" -o "$BUILD_DIR/program.o"
"$LD" -m elf_i386 --build-id=none -T "$ROOT_DIR/scripts/program-elf.ld" \
    -nostdlib -o "$OUTPUT" "$BUILD_DIR/program.o"
