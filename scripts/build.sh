#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
BUILD_DIR="$ROOT_DIR/build"
ISO_ROOT="$BUILD_DIR/iso-root"
USB_IMAGE="$BUILD_DIR/kix-os-usb.img"

CXX="${CXX:-g++}"
CC="${CC:-gcc}"
LD="${LD:-ld}"

for tool in "$CXX" "$CC" "$LD" grub-file grub-mkrescue grub-install parted losetup mkfs.vfat mount umount; do
    if ! command -v "$tool" >/dev/null 2>&1; then
        echo "Missing build tool: $tool" >&2
        exit 1
    fi
done

mkdir -p "$BUILD_DIR" "$ISO_ROOT/boot/grub"

COMMON_FLAGS=(
    -m32
    -std=gnu++17
    -ffreestanding
    -O2
    -Wall
    -Wextra
    -Werror
    -fno-exceptions
    -fno-rtti
    -fno-stack-protector
    -fno-pic
    -fno-pie
    -fno-use-cxa-atexit
    -fno-threadsafe-statics
    -fno-builtin
    -mno-sse
    -mno-mmx
    -msoft-float
    -Ikernel/include
    -Iinclude
)

echo "[1/6] Assembling the Multiboot entry..."
"$CC" -m32 -ffreestanding -fno-pic -fno-pie -c "$ROOT_DIR/boot/boot.S" -o "$BUILD_DIR/boot.o"

echo "[2/6] Compiling the freestanding C++ kernel..."
"$CXX" "${COMMON_FLAGS[@]}" -c "$ROOT_DIR/kernel/src/console.cpp" -o "$BUILD_DIR/console.o"
"$CXX" "${COMMON_FLAGS[@]}" -c "$ROOT_DIR/kernel/src/keyboard.cpp" -o "$BUILD_DIR/keyboard.o"
"$CXX" "${COMMON_FLAGS[@]}" -c "$ROOT_DIR/kernel/src/commands.cpp" -o "$BUILD_DIR/commands.o"
"$CXX" "${COMMON_FLAGS[@]}" -c "$ROOT_DIR/kernel/src/shell.cpp" -o "$BUILD_DIR/shell.o"
"$CXX" "${COMMON_FLAGS[@]}" -c "$ROOT_DIR/kernel/src/kernel.cpp" -o "$BUILD_DIR/kernel.o"
"$CXX" "${COMMON_FLAGS[@]}" -c "$ROOT_DIR/kernel/src/memory.cpp" -o "$BUILD_DIR/memory.o"
"$CXX" "${COMMON_FLAGS[@]}" -c "$ROOT_DIR/drivers/ata/ata.cpp" -o "$BUILD_DIR/ata.o"
"$CXX" "${COMMON_FLAGS[@]}" -c "$ROOT_DIR/filesystem/fat32.cpp" -o "$BUILD_DIR/fat32.o"
"$CXX" "${COMMON_FLAGS[@]}" -c "$ROOT_DIR/editor/nano.cpp" -o "$BUILD_DIR/nano.o"
"$CXX" "${COMMON_FLAGS[@]}" -c "$ROOT_DIR/kernel/src/program.cpp" -o "$BUILD_DIR/program.o"
"$CXX" "${COMMON_FLAGS[@]}" -Wno-misleading-indentation -c "$ROOT_DIR/drivers/usb/uhci.cpp" -o "$BUILD_DIR/uhci.o"

echo "[3/6] Building sample KIX C and C++ programs..."
bash "$ROOT_DIR/scripts/kixcc.sh" "$ROOT_DIR/programs/hello.c" "$BUILD_DIR/HELLO.KX"
bash "$ROOT_DIR/scripts/kixcc.sh" "$ROOT_DIR/programs/hello_cpp.cpp" "$BUILD_DIR/HELLOCPP.KX"

echo "[4/6] Linking and validating the kernel..."
"$LD" -m elf_i386 -T "$ROOT_DIR/linker.ld" -nostdlib -o "$BUILD_DIR/kernel.elf" \
    "$BUILD_DIR/boot.o" \
    "$BUILD_DIR/kernel.o" \
    "$BUILD_DIR/console.o" \
    "$BUILD_DIR/keyboard.o" \
    "$BUILD_DIR/commands.o" \
    "$BUILD_DIR/shell.o" \
    "$BUILD_DIR/memory.o" \
    "$BUILD_DIR/ata.o" \
    "$BUILD_DIR/fat32.o" \
    "$BUILD_DIR/nano.o" \
    "$BUILD_DIR/program.o" \
    "$BUILD_DIR/uhci.o"

grub-file --is-x86-multiboot "$BUILD_DIR/kernel.elf"
cp "$BUILD_DIR/kernel.elf" "$ISO_ROOT/boot/kernel.elf"
cp "$ROOT_DIR/boot/grub/grub.cfg" "$ISO_ROOT/boot/grub/grub.cfg"

echo "[5/6] Creating the bootable BIOS ISO..."
grub-mkrescue -o "$BUILD_DIR/kix-os.iso" "$ISO_ROOT" >/dev/null 2>&1

echo "[6/6] Creating a separate MBR/FAT32 USB disk image..."
truncate -s 512M "$USB_IMAGE"
parted -s "$USB_IMAGE" mklabel msdos
parted -s "$USB_IMAGE" mkpart primary fat32 1MiB 100%
parted -s "$USB_IMAGE" set 1 boot on

LOOP_DEVICE="$(losetup --find --show --partscan "$USB_IMAGE")"
MOUNT_DIR="$(mktemp -d)"
cleanup() {
    set +e
    if mountpoint -q "$MOUNT_DIR"; then
        umount "$MOUNT_DIR"
    fi
    losetup -d "$LOOP_DEVICE" 2>/dev/null
    rmdir "$MOUNT_DIR" 2>/dev/null
}
trap cleanup EXIT

udevadm settle
PART_DEVICE="${LOOP_DEVICE}p1"
if [[ ! -b "$PART_DEVICE" ]]; then
    echo "USB image partition device was not created: $PART_DEVICE" >&2
    exit 1
fi

mkfs.vfat -F 32 -n KIXOS "$PART_DEVICE" >/dev/null
mount "$PART_DEVICE" "$MOUNT_DIR"
mkdir -p "$MOUNT_DIR/boot/grub"
cp "$BUILD_DIR/kernel.elf" "$MOUNT_DIR/boot/kernel.elf"
cp "$ROOT_DIR/boot/grub/grub.cfg" "$MOUNT_DIR/boot/grub/grub.cfg"
cp "$BUILD_DIR/HELLO.KX" "$MOUNT_DIR/HELLO.KX"
cp "$BUILD_DIR/HELLOCPP.KX" "$MOUNT_DIR/HELLOCPP.KX"

grub-install --target=i386-pc \
    --boot-directory="$MOUNT_DIR/boot" \
    --modules="part_msdos fat multiboot normal configfile" \
    --no-floppy --recheck "$LOOP_DEVICE"

sync
umount "$MOUNT_DIR"
losetup -d "$LOOP_DEVICE"
rmdir "$MOUNT_DIR"
trap - EXIT

echo "Build complete:"
echo "  $BUILD_DIR/kernel.elf"
echo "  $BUILD_DIR/HELLO.KX"
echo "  $BUILD_DIR/HELLOCPP.KX"
echo "  $BUILD_DIR/kix-os.iso"
echo "  $USB_IMAGE"
