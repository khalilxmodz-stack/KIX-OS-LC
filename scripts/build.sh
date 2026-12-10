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
for tool in "$CXX" "$CC" "$LD" as objcopy nm grub-file grub-mkrescue grub-install parted losetup mkfs.vfat mount umount curl gzip; do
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
echo "[3/7] Building sample KIX C and C++ programs..."
bash "$ROOT_DIR/scripts/kixcc.sh" "$ROOT_DIR/programs/hello.c" "$BUILD_DIR/HELLO.KX"
bash "$ROOT_DIR/scripts/kixcc.sh" "$ROOT_DIR/programs/hello_cpp.cpp" "$BUILD_DIR/HELLOCPP.KX"
bash "$ROOT_DIR/scripts/kixcc.sh" "$ROOT_DIR/examples/main.cpp" "$BUILD_DIR/MAIN.KX"
bash "$ROOT_DIR/scripts/kixcc.sh" "$ROOT_DIR/examples/main.c" "$BUILD_DIR/MAINC.KX"
bash "$ROOT_DIR/scripts/kixcc.sh" "$ROOT_DIR/programs/cube3d.c" "$BUILD_DIR/CUBE3D.KX"
bash "$ROOT_DIR/scripts/kixcc.sh" "$ROOT_DIR/programs/model3d.c" "$BUILD_DIR/MODEL3D.KX"
bash "$ROOT_DIR/scripts/kixcc.sh" "$ROOT_DIR/programs/gl_triangle.c" "$BUILD_DIR/GLTRI.KX"
bash "$ROOT_DIR/scripts/kixcc.sh" "$ROOT_DIR/programs/kixboy.c" "$BUILD_DIR/KIXBOY.KX"
bash "$ROOT_DIR/scripts/kixcc.sh" "$ROOT_DIR/programs/calc.c" "$BUILD_DIR/CALC.KX"
bash "$ROOT_DIR/scripts/kixcc.sh" "$ROOT_DIR/programs/files.c" "$BUILD_DIR/FILES.KX"
bash "$ROOT_DIR/scripts/kixcc.sh" "$ROOT_DIR/programs/paint.c" "$BUILD_DIR/PAINT.KX"
bash "$ROOT_DIR/scripts/kixcc.sh" "$ROOT_DIR/programs/dosbox.c" "$BUILD_DIR/DOSBOX.KX"
bash "$ROOT_DIR/scripts/kixcc.sh" "$ROOT_DIR/programs/sound.c" "$BUILD_DIR/SOUND.KX"
bash "$ROOT_DIR/scripts/kixcc.sh" "$ROOT_DIR/programs/wavplayer.c" "$BUILD_DIR/WAVPLAY.KX"
bash "$ROOT_DIR/scripts/kixcc.sh" "$ROOT_DIR/programs/nano.c" "$BUILD_DIR/NANO.KX"
bash "$ROOT_DIR/scripts/kixcc.sh" "$ROOT_DIR/programs/basicstudio.c" "$BUILD_DIR/BASICST.KX"
bash "$ROOT_DIR/scripts/kixcc.sh" "$ROOT_DIR/programs/taskmgr.c" "$BUILD_DIR/TASKMGR.KX"
bash "$ROOT_DIR/scripts/kixcc.sh" "$ROOT_DIR/programs/sysmon.c" "$BUILD_DIR/SYSMON.KX"
bash "$ROOT_DIR/scripts/kixcc.sh" "$ROOT_DIR/programs/devgames.c" "$BUILD_DIR/KIXGLDG.KX"
bash "$ROOT_DIR/scripts/kixcc.sh" "$ROOT_DIR/programs/kixgl_lab.c" "$BUILD_DIR/KIXGLAB.KX"
bash "$ROOT_DIR/scripts/kixcc.sh" "$ROOT_DIR/programs/cppstudio.cpp" "$BUILD_DIR/CPPEDIT.KX"
bash "$ROOT_DIR/scripts/kixcc.sh" "$ROOT_DIR/programs/kixcc.c" "$BUILD_DIR/KIXCC.KX"
bash "$ROOT_DIR/scripts/kixcc.sh" "$ROOT_DIR/programs/fileops_probe.c" "$BUILD_DIR/FILEOP.KX"
bash "$ROOT_DIR/scripts/kixcc.sh" "$ROOT_DIR/programs/pngview.cpp" "$BUILD_DIR/PNGVIEW.KX"
bash "$ROOT_DIR/scripts/kixcc.sh" "$ROOT_DIR/programs/wallpaper.cpp" "$BUILD_DIR/WALLPAP.KX"
bash "$ROOT_DIR/scripts/kixcc.sh" "$ROOT_DIR/programs/htmlview.c" "$BUILD_DIR/HTMLVIEW.KX"
bash "$ROOT_DIR/scripts/kixcc.sh" "$ROOT_DIR/programs/games.c" "$BUILD_DIR/GAMES.KX"
python3 "$ROOT_DIR/scripts/make_gameboy_demo.py" "$BUILD_DIR/GAMEBOY.GB"
python3 "$ROOT_DIR/scripts/make_dos_demo.py" "$BUILD_DIR/HELLO.COM" "$BUILD_DIR/FEATURES.COM" "$BUILD_DIR/DOSDEMO.EXE" "$BUILD_DIR/FILEIO.COM"
python3 "$ROOT_DIR/scripts/make_wav_demo.py" "$BUILD_DIR/KIXDEMO.WAV"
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
cp "$BUILD_DIR/HELLO.KX" "$MOUNT_DIR/HELLO.KX"
cp "$BUILD_DIR/HELLOCPP.KX" "$MOUNT_DIR/HELLOCPP.KX"
cp "$BUILD_DIR/MAIN.KX" "$MOUNT_DIR/MAIN.KX"
cp "$BUILD_DIR/MAINC.KX" "$MOUNT_DIR/MAINC.KX"
cp "$BUILD_DIR/CUBE3D.KX" "$MOUNT_DIR/CUBE3D.KX"
cp "$BUILD_DIR/MODEL3D.KX" "$MOUNT_DIR/MODEL3D.KX"
cp "$BUILD_DIR/GLTRI.KX" "$MOUNT_DIR/GLTRI.KX"
cp "$BUILD_DIR/KIXBOY.KX" "$MOUNT_DIR/KIXBOY.KX"
cp "$BUILD_DIR/CALC.KX" "$MOUNT_DIR/CALC.KX"
cp "$BUILD_DIR/FILES.KX" "$MOUNT_DIR/FILES.KX"
cp "$BUILD_DIR/PAINT.KX" "$MOUNT_DIR/PAINT.KX"
cp "$BUILD_DIR/DOSBOX.KX" "$MOUNT_DIR/DOSBOX.KX"
cp "$BUILD_DIR/SOUND.KX" "$MOUNT_DIR/SOUND.KX"
cp "$BUILD_DIR/WAVPLAY.KX" "$MOUNT_DIR/WAVPLAY.KX"
cp "$BUILD_DIR/NANO.KX" "$MOUNT_DIR/NANO.KX"
cp "$BUILD_DIR/BASICST.KX" "$MOUNT_DIR/BASICST.KX"
cp "$BUILD_DIR/TASKMGR.KX" "$MOUNT_DIR/TASKMGR.KX"
cp "$BUILD_DIR/SYSMON.KX" "$MOUNT_DIR/SYSMON.KX"
cp "$BUILD_DIR/KIXDEMO.WAV" "$MOUNT_DIR/KIXDEMO.WAV"
cp "$BUILD_DIR/KIXUNI.KXF" "$MOUNT_DIR/KIXUNI.KXF"
cp "$BUILD_DIR/KIXGLDG.KX" "$MOUNT_DIR/KIXGLDG.KX"
cp "$BUILD_DIR/KIXGLAB.KX" "$MOUNT_DIR/KIXGLAB.KX"
cp "$BUILD_DIR/CPPEDIT.KX" "$MOUNT_DIR/CPPEDIT.KX"
cp "$BUILD_DIR/KIXCC.KX" "$MOUNT_DIR/KIXCC.KX"
cp "$BUILD_DIR/FILEOP.KX" "$MOUNT_DIR/FILEOP.KX"
cp "$BUILD_DIR/PNGVIEW.KX" "$MOUNT_DIR/PNGVIEW.KX"
cp "$BUILD_DIR/WALLPAP.KX" "$MOUNT_DIR/WALLPAP.KX"
cp "$BUILD_DIR/HTMLVIEW.KX" "$MOUNT_DIR/HTMLVIEW.KX"
cp "$BUILD_DIR/GAMES.KX" "$MOUNT_DIR/GAMES.KX"
cp "$BUILD_DIR/HELLO.COM" "$MOUNT_DIR/HELLO.COM"
cp "$BUILD_DIR/FEATURES.COM" "$MOUNT_DIR/FEATURES.COM"
cp "$BUILD_DIR/FILEIO.COM" "$MOUNT_DIR/FILEIO.COM"
cp "$BUILD_DIR/DOSDEMO.EXE" "$MOUNT_DIR/DOSDEMO.EXE"
cp "$BUILD_DIR/GAMEBOY.GB" "$MOUNT_DIR/GAMEBOY.GB"
cp "$ROOT_DIR/examples/GUESS.BAS" "$MOUNT_DIR/GUESS.BAS"
cp "$ROOT_DIR/examples/DEMO.BAS" "$MOUNT_DIR/DEMO.BAS"
cp "$ROOT_DIR/examples/BASICTST.BAS" "$MOUNT_DIR/BASICTST.BAS"
cp "$ROOT_DIR/examples/DEMO.KGL" "$MOUNT_DIR/DEMO.KGL"
cp "$ROOT_DIR/examples/SONG.KMS" "$MOUNT_DIR/SONG.KMS"
cp "$ROOT_DIR/examples/HTMLEXP.HTML" "$MOUNT_DIR/HTMLEXP.HTM"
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
echo "  $BUILD_DIR/MAIN.KX"
echo "  $BUILD_DIR/MAINC.KX"
echo "  $BUILD_DIR/CUBE3D.KX"
echo "  $BUILD_DIR/MODEL3D.KX"
echo "  $BUILD_DIR/GLTRI.KX"
echo "  $BUILD_DIR/KIXBOY.KX"
echo "  $BUILD_DIR/DOSBOX.KX"
echo "  $BUILD_DIR/SOUND.KX"
echo "  $BUILD_DIR/WAVPLAY.KX"
echo "  $BUILD_DIR/NANO.KX"
echo "  $BUILD_DIR/TASKMGR.KX"
echo "  $BUILD_DIR/SYSMON.KX"
echo "  $BUILD_DIR/KIXUNI.KXF"
echo "  $BUILD_DIR/KIXGLDG.KX"
echo "  $BUILD_DIR/KIXGLAB.KX"
echo "  $BUILD_DIR/CPPEDIT.KX"
echo "  $BUILD_DIR/KIXCC.KX"
echo "  $BUILD_DIR/FEATURES.COM"
echo "  $BUILD_DIR/FILEIO.COM"
echo "  $BUILD_DIR/FILEOP.KX"
echo "  $BUILD_DIR/HELLO.COM"
echo "  $BUILD_DIR/GAMEBOY.GB"
echo "  $BUILD_DIR/GUIPROBE.KX"
echo "  $BUILD_DIR/HELLOASM.KX"
echo "  $BUILD_DIR/HELLO.KO"
echo "  $BUILD_DIR/kix-os.iso"
echo "  $USB_IMAGE"
