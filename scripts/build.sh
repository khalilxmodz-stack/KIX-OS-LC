#!/usr/bin/env bash
set -euo pipefail
ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
BUILD_DIR="$ROOT_DIR/build"
ISO_ROOT="$BUILD_DIR/iso-root"
USB_IMAGE="$BUILD_DIR/kix-os-usb.img"
CXX="${CXX:-g++}"
CC="${CC:-gcc}"
LD="${LD:-ld}"
for tool in "$CXX" "$CC" "$LD" as objcopy nm grub-file grub-mkrescue grub-install parted losetup mkfs.vfat mount umount; do
    command -v "$tool" >/dev/null 2>&1 || { echo "Missing build tool: $tool" >&2; exit 1; }
done
mkdir -p "$BUILD_DIR" "$ISO_ROOT/boot/grub"
COMMON_FLAGS=(-m32 -std=gnu++17 -ffreestanding -O2 -Wall -Wextra -Werror
    -fno-exceptions -fno-rtti -fno-stack-protector -fno-pic -fno-pie
    -fno-use-cxa-atexit -fno-threadsafe-statics -fno-builtin
    -mno-sse -mno-mmx -msoft-float -Wno-misleading-indentation -Ikernel/include -Iinclude)
echo "[1/7] Assembling Multiboot and interrupt entry code..."
"$CC" -m32 -ffreestanding -fno-pic -fno-pie -c "$ROOT_DIR/boot/boot.S" -o "$BUILD_DIR/boot.o"
"$CC" -m32 -ffreestanding -fno-pic -fno-pie -c "$ROOT_DIR/kernel/src/interrupts.S" -o "$BUILD_DIR/interrupts.o"
echo "[2/7] Compiling freestanding C++ kernel..."
for source in console keyboard commands shell kernel memory program arch paging resource process service pci driver storage_driver kmod window paint png_viewer; do
    "$CXX" "${COMMON_FLAGS[@]}" -c "$ROOT_DIR/kernel/src/$source.cpp" -o "$BUILD_DIR/$source.o"
done



"$CXX" "${COMMON_FLAGS[@]}" -c "$ROOT_DIR/drivers/usb/usb_hid.cpp" -o "$BUILD_DIR/usb_hid.o"
"$CXX" "${COMMON_FLAGS[@]}" -c "$ROOT_DIR/drivers/usb/usb.cpp" -o "$BUILD_DIR/usb.o"
"$CXX" "${COMMON_FLAGS[@]}" -Wno-misleading-indentation -c "$ROOT_DIR/drivers/usb/uhci.cpp" -o "$BUILD_DIR/uhci.o"
"$CXX" "${COMMON_FLAGS[@]}" -Wno-misleading-indentation -c "$ROOT_DIR/drivers/usb/ehci.cpp" -o "$BUILD_DIR/ehci.o"
"$CXX" "${COMMON_FLAGS[@]}" -c "$ROOT_DIR/drivers/ata/ata.cpp" -o "$BUILD_DIR/ata.o"
"$CXX" "${COMMON_FLAGS[@]}" -c "$ROOT_DIR/filesystem/fat32.cpp" -o "$BUILD_DIR/fat32.o"
"$CXX" "${COMMON_FLAGS[@]}" -c "$ROOT_DIR/editor/nano.cpp" -o "$BUILD_DIR/nano.o"
echo "[3/7] Building sample KIX C and C++ programs..."
bash "$ROOT_DIR/scripts/kixcc.sh" "$ROOT_DIR/programs/hello.c" "$BUILD_DIR/HELLO.KX"
bash "$ROOT_DIR/scripts/kixcc.sh" "$ROOT_DIR/programs/hello_cpp.cpp" "$BUILD_DIR/HELLOCPP.KX"
bash "$ROOT_DIR/scripts/kixcc.sh" "$ROOT_DIR/programs/cube3d.c" "$BUILD_DIR/CUBE3D.KX"
bash "$ROOT_DIR/scripts/kixcc.sh" "$ROOT_DIR/programs/kixboy.c" "$BUILD_DIR/KIXBOY.KX"
python3 "$ROOT_DIR/scripts/make_gameboy_demo.py" "$BUILD_DIR/GAMEBOY.GB"
bash "$ROOT_DIR/scripts/kixcc.sh" "$ROOT_DIR/programs/gui_badbuffer.c" "$BUILD_DIR/GUIPROBE.KX"
bash "$ROOT_DIR/scripts/kixasm.sh" "$ROOT_DIR/programs/hello_asm.S" "$BUILD_DIR/HELLOASM.KX"
bash "$ROOT_DIR/scripts/kixcc.sh" "$ROOT_DIR/programs/isolation_victim.c" "$BUILD_DIR/ISOVIC.KX"
bash "$ROOT_DIR/scripts/kixcc.sh" "$ROOT_DIR/programs/isolation_probe.c" "$BUILD_DIR/ISOPROBE.KX"
bash "$ROOT_DIR/scripts/kixcc.sh" "$ROOT_DIR/programs/isolation_write_probe.c" "$BUILD_DIR/ISOWRITE.KX"
bash "$ROOT_DIR/scripts/kixcc.sh" "$ROOT_DIR/programs/fault_probe.c" "$BUILD_DIR/ISOUDF.KX"
bash "$ROOT_DIR/scripts/kixcc.sh" "$ROOT_DIR/programs/syscall_probe.c" "$BUILD_DIR/SYSCALL.KX"
chmod +x "$ROOT_DIR/scripts/kixmodcc.sh"
bash "$ROOT_DIR/scripts/kixmodcc.sh" "$ROOT_DIR/modules/hello.cpp" "$BUILD_DIR/HELLO.KO"
echo "[4/7] Linking and validating the kernel..."
"$LD" -m elf_i386 -T "$ROOT_DIR/linker.ld" -nostdlib -o "$BUILD_DIR/kernel.elf" \
    "$BUILD_DIR/boot.o" "$BUILD_DIR/interrupts.o" "$BUILD_DIR/kernel.o" \
    "$BUILD_DIR/console.o" "$BUILD_DIR/keyboard.o" "$BUILD_DIR/commands.o" \
    "$BUILD_DIR/shell.o" "$BUILD_DIR/memory.o" "$BUILD_DIR/program.o" \
    "$BUILD_DIR/arch.o" "$BUILD_DIR/paging.o" "$BUILD_DIR/resource.o" "$BUILD_DIR/process.o" \
    "$BUILD_DIR/service.o" "$BUILD_DIR/pci.o" "$BUILD_DIR/driver.o" "$BUILD_DIR/storage_driver.o" \
    "$BUILD_DIR/ata.o" "$BUILD_DIR/fat32.o" \
    "$BUILD_DIR/nano.o" "$BUILD_DIR/window.o" "$BUILD_DIR/paint.o" "$BUILD_DIR/png_viewer.o" "$BUILD_DIR/uhci.o" "$BUILD_DIR/ehci.o" "$BUILD_DIR/usb_hid.o" "$BUILD_DIR/usb.o" "$BUILD_DIR/kmod.o"
grub-file --is-x86-multiboot "$BUILD_DIR/kernel.elf"
cp "$BUILD_DIR/kernel.elf" "$ISO_ROOT/boot/kernel.elf"
cp "$ROOT_DIR/boot/grub/grub.cfg" "$ISO_ROOT/boot/grub/grub.cfg"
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
cp "$ROOT_DIR/boot/grub/grub.cfg" "$MOUNT_DIR/boot/grub/grub.cfg"
cp "$BUILD_DIR/HELLO.KX" "$MOUNT_DIR/HELLO.KX"
cp "$BUILD_DIR/HELLOCPP.KX" "$MOUNT_DIR/HELLOCPP.KX"
cp "$BUILD_DIR/CUBE3D.KX" "$MOUNT_DIR/CUBE3D.KX"
cp "$BUILD_DIR/KIXBOY.KX" "$MOUNT_DIR/KIXBOY.KX"
cp "$BUILD_DIR/GAMEBOY.GB" "$MOUNT_DIR/GAMEBOY.GB"
cp "$BUILD_DIR/GUIPROBE.KX" "$MOUNT_DIR/GUIPROBE.KX"
cp "$BUILD_DIR/HELLOASM.KX" "$MOUNT_DIR/HELLOASM.KX"
cp "$BUILD_DIR/ISOVIC.KX" "$MOUNT_DIR/ISOVIC.KX"
cp "$BUILD_DIR/ISOPROBE.KX" "$MOUNT_DIR/ISOPROBE.KX"
cp "$BUILD_DIR/ISOWRITE.KX" "$MOUNT_DIR/ISOWRITE.KX"
cp "$BUILD_DIR/ISOUDF.KX" "$MOUNT_DIR/ISOUDF.KX"
cp "$BUILD_DIR/SYSCALL.KX" "$MOUNT_DIR/SYSCALL.KX"
cp "$BUILD_DIR/HELLO.KO" "$MOUNT_DIR/HELLO.KO"
cp "$ROOT_DIR/assets/SMOKE.PNG" "$MOUNT_DIR/SMOKE.PNG"
cp "$ROOT_DIR/assets/KIX-NEBULA.PNG" "$MOUNT_DIR/NEBULA.PNG"
cp "$ROOT_DIR/assets/KIX-DAWN.PNG" "$MOUNT_DIR/DAWN.PNG"
cp "$ROOT_DIR/assets/KIX-FOREST.PNG" "$MOUNT_DIR/FOREST.PNG"
cp "$ROOT_DIR/assets/KIX-CIRCUIT.PNG" "$MOUNT_DIR/CIRCUIT.PNG"
grub-install --target=i386-pc --boot-directory="$MOUNT_DIR/boot" \
    --modules="part_msdos fat multiboot normal configfile" --no-floppy --recheck "$LOOP_DEVICE"
sync
umount "$MOUNT_DIR"
losetup -d "$LOOP_DEVICE"
rmdir "$MOUNT_DIR"
trap - EXIT
echo "Build complete:"
echo "  $BUILD_DIR/kernel.elf"
echo "  $BUILD_DIR/HELLO.KX"
echo "  $BUILD_DIR/HELLOCPP.KX"
echo "  $BUILD_DIR/CUBE3D.KX"
echo "  $BUILD_DIR/KIXBOY.KX"
echo "  $BUILD_DIR/GAMEBOY.GB"
echo "  $BUILD_DIR/GUIPROBE.KX"
echo "  $BUILD_DIR/HELLOASM.KX"
echo "  $BUILD_DIR/HELLO.KO"
echo "  $BUILD_DIR/kix-os.iso"
echo "  $USB_IMAGE"
