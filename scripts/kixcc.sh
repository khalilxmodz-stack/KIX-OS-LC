#!/usr/bin/env bash
set -euo pipefail
ROOT_DIR="$(cd "$(dirname "$0")/.." && pwd)"
if [[ $# -ne 2 ]]; then
    echo "Usage: scripts/kixcc.sh source.c|source.cpp output.KX" >&2
    exit 2
fi
SOURCE="$1"
OUTPUT="$2"
EXTENSION="$(printf '%s' "$SOURCE" | sed 's/.*\.//')"
BUILD_DIR="$(mktemp -d)"
compile_cached() {
    if command -v ccache >/dev/null 2>&1; then
        ccache "$@"
    else
        "$@"
    fi
}
trap 'rm -rf "$BUILD_DIR"' EXIT

if [[ "$EXTENSION" == "c" ]]; then
    COMPILER="$(command -v gcc)"
    compile_cached "$COMPILER" -m32 -std=gnu11 -O2 -Wall -Wextra -Werror \
        -ffreestanding -fno-pic -fno-pie -fno-stack-protector -fno-builtin \
        -fno-unwind-tables -fno-asynchronous-unwind-tables \
        -mno-sse -mno-mmx -msoft-float -I"$ROOT_DIR/include" \
        -c "$SOURCE" -o "$BUILD_DIR/program.o"
elif [[ "$EXTENSION" == "cpp" || "$EXTENSION" == "cc" || "$EXTENSION" == "cxx" ]]; then
    COMPILER="$(command -v g++)"
    "$COMPILER" -m32 -std=gnu++17 -O2 -Wall -Wextra -Werror \
        -ffreestanding -fno-pic -fno-pie -fno-stack-protector -fno-builtin \
        -fno-exceptions -fno-rtti -fno-use-cxa-atexit -fno-threadsafe-statics \
        -fno-unwind-tables -fno-asynchronous-unwind-tables \
        -mno-sse -mno-mmx -msoft-float -I"$ROOT_DIR/include" \
        -c "$SOURCE" -o "$BUILD_DIR/program.o"
else
    echo "Unsupported source extension: $EXTENSION" >&2
    exit 2
fi

ld -m elf_i386 -T "$ROOT_DIR/scripts/program.ld" -nostdlib \
    -o "$BUILD_DIR/program.elf" "$BUILD_DIR/program.o"
objcopy -O binary --only-section=.text --only-section=.rodata \
    --only-section=.data "$BUILD_DIR/program.elf" "$BUILD_DIR/payload.bin"
nm -n "$BUILD_DIR/program.elf" > "$BUILD_DIR/symbols.txt"
python3 "$ROOT_DIR/scripts/pack_program.py" \
    "$BUILD_DIR/payload.bin" "$BUILD_DIR/symbols.txt" "$OUTPUT"
