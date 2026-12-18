#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
BUILD_DIR="${BUILD_DIR:-$ROOT_DIR/build}"
if [[ $# -ne 2 ]]; then
    echo "Usage: scripts/kix-tinycc.sh output.KX output-libtcc1.a" >&2
    exit 2
fi
TCC_OUTPUT="$1"
LIBTCC1_OUTPUT="$2"
CC="${CC:-gcc}"
AR="${AR:-ar}"
OBJCOPY="${OBJCOPY:-objcopy}"
NM="${NM:-nm}"
for tool in "$CC" "$AR" "$OBJCOPY" "$NM" python3; do
    command -v "$tool" >/dev/null 2>&1 || { echo "Missing TinyCC build tool: $tool" >&2; exit 1; }
done

TCC_DIR="$ROOT_DIR/third_party/tinycc"
WORK="$(mktemp -d "$BUILD_DIR/tinycc.XXXXXX")"
trap 'rm -rf "$WORK"' EXIT

COMMON_FLAGS=(
    -m32 -mlong-double-64 -std=gnu11 -O2 -w
    -ffreestanding -fno-builtin -fno-pic -fno-pie -fno-stack-protector
    -fno-unwind-tables -fno-asynchronous-unwind-tables -fno-omit-frame-pointer
    -ffunction-sections -fdata-sections -fno-common
    -mno-sse -mno-mmx -msoft-float -nostdinc
    -I"$TCC_DIR/kix_include"
    -I"$TCC_DIR/include"
    -I"$TCC_DIR"
    -I"$ROOT_DIR/include"
    -I"$ROOT_DIR/programs"
    -D__KIX_OS__=1 -DTCC_TARGET_I386=1 -DTCC_IS_NATIVE=1
    -DCONFIG_TCC_STATIC=1 -DCONFIG_TCC_BACKTRACE=0
    -DCONFIG_TCC_BCHECK=0 -DCONFIG_TCC_SEMLOCK=0
)
compile_c() {
    local source="$1"
    local output="$2"
    "$CC" "${COMMON_FLAGS[@]}" -c "$source" -o "$output"
}
compile_asm() {
    local source="$1"
    local output="$2"
    "$CC" -m32 -ffreestanding -fno-pic -fno-pie -c "$source" -o "$output"
}
TCC_FLAGS=()
for flag in "${COMMON_FLAGS[@]}"; do
    [[ "$flag" == "-msoft-float" ]] || TCC_FLAGS+=("$flag")
done
TCC_FLAGS+=(-mfpmath=387 -m80387)

echo "[TinyCC] Compiling upstream libtcc (i386, in-memory mode)..."
"$CC" "${TCC_FLAGS[@]}" -c "$TCC_DIR/libtcc.c" -o "$WORK/libtcc.o"
compile_c "$ROOT_DIR/programs/tinycc_runtime.c" "$WORK/tinycc_runtime.o"
compile_c "$ROOT_DIR/programs/tinycc.c" "$WORK/tinycc_app.o"
compile_asm "$ROOT_DIR/programs/tinycc_setjmp.S" "$WORK/tinycc_setjmp.o"
"$CC" "${TCC_FLAGS[@]}" -c "$ROOT_DIR/programs/tinycc_x87.c" -o "$WORK/tinycc_x87.o"

echo "[TinyCC] Building the upstream i386 libtcc1 runtime archive..."
LIB_OBJECTS=()
for source in libtcc1.c builtin.c stdatomic.c dsohandle.c; do
    object="$WORK/${source%.*}.o"
    compile_c "$TCC_DIR/lib/$source" "$object"
    LIB_OBJECTS+=("$object")
done
for source in atomic.S alloca.S alloca-bt.S pic86.S; do
    object="$WORK/${source%.*}.o"
    compile_asm "$TCC_DIR/lib/$source" "$object"
    LIB_OBJECTS+=("$object")
done
mkdir -p "$(dirname "$LIBTCC1_OUTPUT")"
rm -f "$LIBTCC1_OUTPUT"
"$AR" rcs "$LIBTCC1_OUTPUT" "${LIB_OBJECTS[@]}"

echo "[TinyCC] Linking the Ring 3 compiler application..."
"$CC" -m32 -mfpmath=387 -m80387 -mno-sse -mno-mmx -nostdlib -no-pie \
    -Wl,-T,"$ROOT_DIR/scripts/program.ld" \
    -Wl,--gc-sections -Wl,--build-id=none \
    "$WORK/libtcc.o" "$WORK/tinycc_runtime.o" "$WORK/tinycc_app.o" "$WORK/tinycc_setjmp.o" "$WORK/tinycc_x87.o" \
    -lgcc -o "$WORK/TCC.ELF"
"$OBJCOPY" -O binary --only-section=.text --only-section=.rodata --only-section=.data \
    "$WORK/TCC.ELF" "$WORK/TCC.BIN"
"$NM" -n "$WORK/TCC.ELF" > "$WORK/TCC.SYMS"
python3 "$ROOT_DIR/scripts/pack_program.py" "$WORK/TCC.BIN" "$WORK/TCC.SYMS" "$TCC_OUTPUT"
echo "Created TinyCC compiler app: $TCC_OUTPUT"
echo "Created upstream i386 runtime archive: $LIBTCC1_OUTPUT"
