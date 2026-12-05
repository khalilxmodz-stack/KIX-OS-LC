# KIX OS

**KIX OS** is a small, custom 32-bit x86 operating system designed for older BIOS-based PCs and USB flash drives.

## Target hardware

- Intel Pentium 4 / compatible x86 processors
- 32-bit protected mode
- 2 GB RAM target
- Legacy BIOS and MBR boot
- FAT32 USB storage
- VGA text console; no graphics card or desktop environment required

## Current development status

### KIX OS 0.1 — bootable console milestone

- GRUB 2 Multiboot 1 boot path for Legacy BIOS
- Freestanding C++ kernel with a small Assembly entry point
- VGA text output
- Polled PS/2 keyboard input
- Initial interactive shell: `help`, `clear`, `about`, `version`, `echo`, `cpu`, `mem`, `reboot`, and `halt`
- GitHub Actions builds a bootable ISO and a partitioned MBR/FAT32 USB disk image

This milestone is an early kernel shell, **not yet a complete development OS**. FAT32 file operations, a Nano-style editor, program loading, and an in-system C/C++ compiler are future milestones.

## Build locally

On Ubuntu/Debian, install:

```sh
sudo apt-get update
sudo apt-get install -y build-essential grub-pc-bin grub-common xorriso dosfstools mtools parted
```

Then run:

```sh
make
```

Build outputs are placed in `build/`:

- `kernel.elf` — Multiboot 1 kernel
- `kix-os.iso` — bootable BIOS ISO
- `kix-os-usb.img` — 512 MiB MBR/FAT32 USB disk image

## Test

Use QEMU or another x86 emulator first:

```sh
qemu-system-i386 -cdrom build/kix-os.iso -m 128M
```

Do not write the USB image to a physical drive until you have verified the target device. Writing a disk image to a device erases that device.

## Project layout

- `boot/` — GRUB configuration and Multiboot entry code
- `kernel/` — freestanding C++ kernel and headers
- `scripts/` — build and USB-image scripts
- `.github/workflows/` — automated CI builds

## Design decisions

- Custom kernel; no Linux kernel dependency
- C++ as the primary implementation language
- Small Assembly entry stub where the CPU/boot protocol requires it
- GRUB 2 for the initial bootloader
- FAT32 as the planned USB filesystem
- Text-only interface for low-resource hardware

Made by **khalilxmodz™**
