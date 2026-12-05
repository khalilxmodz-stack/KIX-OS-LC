# KIX OS

**KIX OS** is a custom C++ 32-bit x86 operating system targeting older Legacy BIOS computers and text-mode hardware.

## Target

- Intel Pentium 4 / compatible 32-bit x86
- 2 GB RAM target
- Legacy BIOS, MBR and GRUB 2 Multiboot 1
- VGA text console and PS/2 keyboard
- FAT32 storage
- No desktop environment or dedicated graphics card

## Current development status

### KIX OS 0.2-dev

- Freestanding C++ kernel and a small Assembly boot entry
- VGA text console with hardware cursor positioning
- PS/2 keyboard input, navigation keys and Ctrl shortcuts
- Multiboot memory-map physical page allocator (4 KiB pages)
- Kernel heap allocator with split/coalesce support (`kmalloc` / `kfree`)
- Polling ATA PIO LBA28 block device driver
- FAT32 mount, directory traversal, file read/write, create and delete
- Shell commands: `help`, `clear`, `about`, `version`, `echo`, `cpu`, `mem`, `ls`, `cd`, `pwd`, `mkdir`, `touch`, `cat`, `rm`, `nano`, `reboot`, `halt`
- Nano-style text editor with arrows, Home/End, Delete, Ctrl+S and Ctrl+Q
- GitHub Actions builds a bootable BIOS ISO and a 512 MiB MBR/FAT32 USB disk image

### Current storage limitation

The FAT32 filesystem is connected to the ATA PIO block-device backend. This supports compatible PATA/IDE disks. **USB Mass Storage (UHCI/OHCI/EHCI + Bulk-Only Transport) is not implemented yet**, so the kernel cannot currently access a USB flash drive directly after GRUB hands off control. The USB image created by CI is partitioned and formatted as MBR/FAT32 with GRUB installed, but direct kernel USB access is a future driver milestone.

### Filesystem limitations

- FAT32 short 8.3 filenames are supported; long filename (VFAT LFN) entries are ignored.
- The editor currently has an 8 KiB in-memory document limit.
- `rm` deletes files and empty directories only.
- ATA PIO uses polling and LBA28; DMA and LBA48 are not implemented.
- Paging, userspace isolation, program execution and the in-system C/C++ compiler are future milestones.

## Build locally

On Ubuntu/Debian:

```sh
sudo apt-get update
sudo apt-get install -y build-essential grub-pc-bin grub-common xorriso dosfstools mtools parted
make
```

Outputs in `build/`:

- `kernel.elf`
- `kix-os.iso`
- `kix-os-usb.img`

Test the ISO in QEMU before using physical hardware:

```sh
qemu-system-i386 -cdrom build/kix-os.iso -m 128M
```

Never write a disk image to a physical device until you have checked the target device; writing an image erases it.

## Layout

- `boot/` — Multiboot entry and GRUB
- `kernel/` — Kernel, memory manager, console, keyboard and shell
- `drivers/ata/` — ATA PIO block device
- `filesystem/` — FAT32 implementation
- `editor/` — Nano-style editor
- `scripts/` — image builder
- `.github/workflows/` — CI

Made by **khalilxmodz™**
