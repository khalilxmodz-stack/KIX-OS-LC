#!/usr/bin/env bash
set -euo pipefail
if [[ $# -ne 2 ]]; then
  echo "Usage: scripts/kixmodcc.sh source.cpp output.ko" >&2
  exit 2
fi
CXX="${CXX:-g++}"
if command -v ccache >/dev/null 2>&1; then
  ccache "$CXX" -m32 -std=gnu++17 -ffreestanding -O2 -Wall -Wextra -Werror \
  -fno-exceptions -fno-rtti -fno-stack-protector -fno-pic -fno-pie \
  -fno-use-cxa-atexit -fno-threadsafe-statics -fno-builtin \
  -fno-asynchronous-unwind-tables -fno-unwind-tables \
  -mno-sse -mno-mmx -msoft-float -c "$1" -o "$2"
else
  "$CXX" -m32 -std=gnu++17 -ffreestanding -O2 -Wall -Wextra -Werror \\
    -fno-exceptions -fno-rtti -fno-stack-protector -fno-pic -fno-pie \\
    -fno-use-cxa-atexit -fno-threadsafe-statics -fno-builtin \\
    -fno-asynchronous-unwind-tables -fno-unwind-tables \\
    -mno-sse -mno-mmx -msoft-float -c "$1" -o "$2"
fi
echo "Created ELF32 relocatable KIX kernel module: $2"
