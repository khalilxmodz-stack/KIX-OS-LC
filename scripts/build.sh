#!/usr/bin/env bash
set -euo pipefail
ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
BUILD_DIR="$ROOT_DIR/build"
ISO_ROOT="$BUILD_DIR/iso-root"
USB_IMAGE="$BUILD_DIR/kix-os-usb.img"
VERSION_FILE="$ROOT_DIR/VERSION"
if [[ ! -s "$VERSION_FILE" ]]; then echo "Missing VERSION file." >&2; exit 2; fi
KIX_VERSION="$(tr -d '\r\n' < "$VERSION_FILE")"
if [[ ! "$KIX_VERSION" =~ ^[0-9]+\.[0-9]+(-[A-Za-z0-9.-]+)?$ ]]; then echo "Invalid VERSION value: $KIX_VERSION" >&2; exit 2; fi
CXX="${CXX:-g++}"
CC="${CC:-gcc}"
LD="${LD:-ld}"
for tool in "$CXX" "$CC" "$LD" as ar objcopy nm grub-file grub-mkrescue grub-install parted losetup mkfs.vfat mount umount curl gzip; do
    command -v "$tool" >/dev/null 2>&1 || { echo "Missing build tool: $tool" >&2; exit 1; }
done
mkdir -p "$BUILD_DIR" "$ISO_ROOT/boot/grub"
COMMON_FLAGS=(-m32 -std=gnu++17 -ffreestanding -O2 -Wall -Wextra -Werror
    -fno-exceptions -fno-rtti -fno-stack-protector -fno-pic -fno-pie
    -fno-use-cxa-atexit -fno-threadsafe-statics -fno-builtin
    -mno-sse -mno-mmx -msoft-float -Wno-misleading-indentation -DKIX_VERSION=\"${KIX_VERSION}\" -Ikernel/include -Iinclude -Idrivers/audio)
echo "[1/7] Assembling Multiboot and interrupt entry code..."
"$CC" -m32 -ffreestanding -fno-pic -fno-pie -c "$ROOT_DIR/boot/boot.S" -o "$BUILD_DIR/boot.o"
"$CC" -m32 -ffreestanding -fno-pic -fno-pie -c "$ROOT_DIR/kernel/src/interrupts.S" -o "$BUILD_DIR/interrupts.o"
echo "[2/7] Compiling freestanding C++ kernel..."
compile_object() {
    local source_path="$1"
    local object_name="${source_path##*/}"
    if command -v ccache >/dev/null 2>&1; then
        ccache "$CXX" "${COMMON_FLAGS[@]}" -c "$ROOT_DIR/$source_path.cpp" -o "$BUILD_DIR/$object_name.o"
    else
        "$CXX" "${COMMON_FLAGS[@]}" -c "$ROOT_DIR/$source_path.cpp" -o "$BUILD_DIR/$object_name.o"
    fi
}
CXX_SOURCES=(
    kernel/src/console kernel/src/keyboard kernel/src/commands kernel/src/shell
    kernel/src/kernel kernel/src/memory kernel/src/program kernel/src/basic kernel/src/arch kernel/src/unicode
    kernel/src/paging kernel/src/resource kernel/src/process kernel/src/service
    kernel/src/pci kernel/src/driver kernel/src/storage_driver kernel/src/kmod
    kernel/src/window kernel/src/paint kernel/src/png_viewer kernel/src/auth kernel/src/html_viewer
    drivers/usb/usb_hid drivers/usb/usb drivers/usb/uhci drivers/usb/ehci
    drivers/audio/ac97 drivers/ata/ata filesystem/fat32 editor/nano
)
BUILD_JOBS="${BUILD_JOBS:-2}"
if [[ ! "$BUILD_JOBS" =~ ^[1-4]$ ]]; then
    echo "BUILD_JOBS must be between 1 and 4." >&2
    exit 2
fi
echo "Compiling ${#CXX_SOURCES[@]} C++ units with up to $BUILD_JOBS parallel jobs..."
for ((start = 0; start < ${#CXX_SOURCES[@]}; start += BUILD_JOBS)); do
    pids=()
    for ((i = start; i < start + BUILD_JOBS && i < ${#CXX_SOURCES[@]}; ++i)); do
        compile_object "${CXX_SOURCES[i]}" &
        pids+=("$!")
    done
    failed=0
    for pid in "${pids[@]}"; do
        if ! wait "$pid"; then failed=1; fi
    done
    if (( failed )); then
        echo "C++ compilation batch failed." >&2
        exit 1
    fi
done
echo "[3/7] Building the essential Ring 3 applications..."
bash "$ROOT_DIR/scripts/kixcc.sh" "$ROOT_DIR/programs/files.c" "$BUILD_DIR/FILES.KX"
bash "$ROOT_DIR/scripts/kixcc.sh" "$ROOT_DIR/programs/nano.c" "$BUILD_DIR/NANO.KX"
bash "$ROOT_DIR/scripts/kixelf.sh" "$ROOT_DIR/examples/HELLO.C" "$BUILD_DIR/HELLO.ELF"
bash "$ROOT_DIR/scripts/kix-tinycc.sh" "$BUILD_DIR/TCC.KX" "$BUILD_DIR/libtcc1.a"
UNIFONT_HEX="/usr/share/unifont/unifont.hex"
if [[ -s "$UNIFONT_HEX" ]]; then
    echo "Using the Ubuntu-packaged Unifont source: $UNIFONT_HEX"
else
    echo "Packaged Unifont source not found; downloading the upstream font..."
    curl -fL --connect-timeout 15 --max-time 120 --retry 3 --retry-all-errors --retry-delay 2 \
        "https://unifoundry.com/pub/unifont/unifont-18.0.02/font-builds/unifont-18.0.02.hex.gz" \
        -o "$BUILD_DIR/unifont.hex.gz"
    gzip -dc "$BUILD_DIR/unifont.hex.gz" > "$BUILD_DIR/unifont.hex"
    UNIFONT_HEX="$BUILD_DIR/unifont.hex"
fi
python3 "$ROOT_DIR/scripts/make_unifont.py" "$UNIFONT_HEX" "$BUILD_DIR/KIXUNI.KXF"
echo "[4/7] Linking and validating the kernel..."
"$LD" -m elf_i386 -T "$ROOT_DIR/linker.ld" -nostdlib -o "$BUILD_DIR/kernel.elf" \
    "$BUILD_DIR/boot.o" "$BUILD_DIR/interrupts.o" "$BUILD_DIR/kernel.o" \
    "$BUILD_DIR/console.o" "$BUILD_DIR/keyboard.o" "$BUILD_DIR/commands.o" \
    "$BUILD_DIR/shell.o" "$BUILD_DIR/memory.o" "$BUILD_DIR/program.o" "$BUILD_DIR/basic.o" \
    "$BUILD_DIR/arch.o" "$BUILD_DIR/paging.o" "$BUILD_DIR/resource.o" "$BUILD_DIR/process.o" \
    "$BUILD_DIR/service.o" "$BUILD_DIR/auth.o" "$BUILD_DIR/unicode.o" "$BUILD_DIR/html_viewer.o" "$BUILD_DIR/pci.o" "$BUILD_DIR/driver.o" "$BUILD_DIR/storage_driver.o" "$BUILD_DIR/ac97.o" \
    "$BUILD_DIR/ata.o" "$BUILD_DIR/fat32.o" \
    "$BUILD_DIR/nano.o" "$BUILD_DIR/window.o" "$BUILD_DIR/paint.o" "$BUILD_DIR/png_viewer.o" "$BUILD_DIR/uhci.o" "$BUILD_DIR/ehci.o" "$BUILD_DIR/usb_hid.o" "$BUILD_DIR/usb.o" "$BUILD_DIR/kmod.o"
grub-file --is-x86-multiboot "$BUILD_DIR/kernel.elf"
cp "$BUILD_DIR/kernel.elf" "$ISO_ROOT/boot/kernel.elf"
sed "s/@KIX_VERSION@/${KIX_VERSION}/g" "$ROOT_DIR/boot/grub/grub.cfg" > "$ISO_ROOT/boot/grub/grub.cfg"
echo "[5/7] Creating BIOS ISO..."
grub-mkrescue -o "$BUILD_DIR/kix-os.iso" "$ISO_ROOT" >/dev/null 2>&1
echo "[6/7] Creating MBR/FAT32 USB image..."
truncate -s 512M "$USB_IMAGE"
parted -s "$USB_IMAGE" mklabel msdos
parted -s "$USB_IMAGE" mkpart primary fat32 1MiB 100%
parted -s "$USB_IMAGE" set 1 boot on
LOOP_DEVICE="$(losetup --find --show --partscan "$USB_IMAGE")"
MOUNT_DIR="$(mktemp -d)"
cleanup(){ set +e; if mountpoint -q "$MOUNT_DIR"; then umount "$MOUNT_DIR"; fi; losetup -d "$LOOP_DEVICE" 2>/dev/null; rmdir "$MOUNT_DIR" 2>/dev/null; }
trap cleanup EXIT
udevadm settle
PART_DEVICE="${LOOP_DEVICE}p1"
if [[ ! -b "$PART_DEVICE" ]]; then echo "USB image partition device was not created: $PART_DEVICE" >&2; exit 1; fi
mkfs.vfat -F 32 -n KIXOS "$PART_DEVICE" >/dev/null
mount "$PART_DEVICE" "$MOUNT_DIR"
mkdir -p "$MOUNT_DIR/boot/grub"
cp "$BUILD_DIR/kernel.elf" "$MOUNT_DIR/boot/kernel.elf"
sed "s/@KIX_VERSION@/${KIX_VERSION}/g" "$ROOT_DIR/boot/grub/grub.cfg" > "$MOUNT_DIR/boot/grub/grub.cfg"
cp "$BUILD_DIR/FILES.KX" "$MOUNT_DIR/FILES.KX"
cp "$BUILD_DIR/NANO.KX" "$MOUNT_DIR/NANO.KX"
cp "$BUILD_DIR/TCC.KX" "$MOUNT_DIR/TCC.KX"
cp "$BUILD_DIR/libtcc1.a" "$MOUNT_DIR/libtcc1.a"
cp "$BUILD_DIR/KIXUNI.KXF" "$MOUNT_DIR/KIXUNI.KXF"
cp "$ROOT_DIR/examples/HELLO.C" "$MOUNT_DIR/HELLO.C"
cp "$BUILD_DIR/HELLO.ELF" "$MOUNT_DIR/HELLO.ELF"
cp "$ROOT_DIR/examples/TCCHELLO.C" "$MOUNT_DIR/TCCHELLO.C"
cp "$ROOT_DIR/third_party/tinycc/kix_include/assert.h" "$MOUNT_DIR/ASSERT.H"
cp "$ROOT_DIR/third_party/tinycc/kix_include/ctype.h" "$MOUNT_DIR/CTYPE.H"
cp "$ROOT_DIR/third_party/tinycc/kix_include/errno.h" "$MOUNT_DIR/ERRNO.H"
cp "$ROOT_DIR/third_party/tinycc/kix_include/float.h" "$MOUNT_DIR/FLOAT.H"
cp "$ROOT_DIR/third_party/tinycc/kix_include/fcntl.h" "$MOUNT_DIR/FCNTL.H"
cp "$ROOT_DIR/third_party/tinycc/kix_include/limits.h" "$MOUNT_DIR/LIMITS.H"
cp "$ROOT_DIR/third_party/tinycc/kix_include/inttypes.h" "$MOUNT_DIR/INTTYPES.H"
cp "$ROOT_DIR/third_party/tinycc/kix_include/math.h" "$MOUNT_DIR/MATH.H"
cp "$ROOT_DIR/third_party/tinycc/kix_include/stdarg.h" "$MOUNT_DIR/STDARG.H"
cp "$ROOT_DIR/third_party/tinycc/kix_include/stdbool.h" "$MOUNT_DIR/STDBOOL.H"
cp "$ROOT_DIR/third_party/tinycc/kix_include/stddef.h" "$MOUNT_DIR/STDDEF.H"
cp "$ROOT_DIR/third_party/tinycc/kix_include/stdint.h" "$MOUNT_DIR/STDINT.H"
cp "$ROOT_DIR/third_party/tinycc/kix_include/setjmp.h" "$MOUNT_DIR/SETJMP.H"
cp "$ROOT_DIR/third_party/tinycc/kix_include/stdio.h" "$MOUNT_DIR/STDIO.H"
cp "$ROOT_DIR/third_party/tinycc/kix_include/stdlib.h" "$MOUNT_DIR/STDLIB.H"
cp "$ROOT_DIR/third_party/tinycc/kix_include/string.h" "$MOUNT_DIR/STRING.H"
cp "$ROOT_DIR/third_party/tinycc/kix_include/time.h" "$MOUNT_DIR/TIME.H"
cp "$ROOT_DIR/third_party/tinycc/kix_include/unistd.h" "$MOUNT_DIR/UNISTD.H"
cp "$ROOT_DIR/third_party/tinycc/include/tccdefs.h" "$MOUNT_DIR/TCCDEFS.H"
mkdir -p "$MOUNT_DIR/SYS"
cp "$ROOT_DIR/third_party/tinycc/kix_include/sys/"*.h "$MOUNT_DIR/SYS/"
grub-install --target=i386-pc --boot-directory="$MOUNT_DIR/boot" \
    --modules="part_msdos fat multiboot normal configfile" --no-floppy --recheck "$LOOP_DEVICE"
sync
umount "$MOUNT_DIR"
losetup -d "$LOOP_DEVICE"
rmdir "$MOUNT_DIR"
trap - EXIT
echo "Build complete:"
echo "  $BUILD_DIR/kernel.elf"
echo "  $BUILD_DIR/FILES.KX"
echo "  $BUILD_DIR/NANO.KX"
echo "  $BUILD_DIR/TCC.KX"
echo "  $BUILD_DIR/libtcc1.a"
echo "  $BUILD_DIR/HELLO.ELF"
echo "  $BUILD_DIR/KIXUNI.KXF"
echo "  $BUILD_DIR/kix-os.iso"
echo "  $USB_IMAGE"
