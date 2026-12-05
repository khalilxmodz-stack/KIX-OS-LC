# KIX OS

**KIX OS** is a custom C++ 32-bit x86 operating system for Legacy BIOS computers and text-mode hardware.

## Target

- Intel Pentium 4 / compatible 32-bit x86
- 2 GB RAM target
- Legacy BIOS, MBR and GRUB 2 Multiboot 1
- VGA text console and PS/2 keyboard
- FAT32 storage and USB mass storage
- No desktop environment or dedicated graphics card

## KIX OS 0.5-dev

- Freestanding C++ kernel with a small Assembly Multiboot entry
- VGA console with hardware cursor and QEMU debug-console output
- PS/2 keyboard input, navigation keys and Ctrl shortcuts
- Physical page allocator with separate usable, reserved and allocated frame maps
- Kernel heap with aligned allocations, split/coalesce, double-free protection and usage counters
- Reserved 4 MiB KX32 program load area
- USB 1.1 UHCI controller support and USB Mass Storage Bulk-Only Transport
- SCSI READ CAPACITY, READ(10) and WRITE(10) for 512-byte USB mass-storage devices
- ATA PIO LBA28 fallback for compatible IDE/PATA disks
- FAT32 mount from MBR partition tables or a superfloppy volume
- FAT32 BPB validation, partition bounds, mirrored/active FAT handling and bounded cluster-chain traversal
- File and directory operations: list, change directory, create, read, write and delete empty directories
- Nano-style editor with arrows, Home/End, Delete, Ctrl+S and Ctrl+Q
- KX32 native program format and ring-0 loader
- Host-side kixcc.sh build helper for freestanding C and a limited C++ subset
- C and C++ sample programs included in the USB disk image
- GitHub Actions kernel/ISO/disk-image build and QEMU smoke test

## Storage limitations

- USB support currently targets **UHCI 1.1** controllers and USB Mass Storage devices using Bulk-Only Transport. OHCI, EHCI, xHCI, USB hubs and other USB classes are not implemented. Many USB 2.0/3.0 flash drives require an EHCI/xHCI controller and will not work through this driver.
- ATA support remains polling PIO with LBA28; DMA and LBA48 are not implemented.
- FAT32 names are limited to 8.3 short names. VFAT long filenames and Unicode names are not implemented.
- The filesystem does not provide journaling or automatic repair after an interrupted write. Always test with a disposable virtual disk before using important data.
- USB block I/O currently expects 512-byte sectors.

## Memory limitations

- Physical address tracking is limited to the first 2 GiB.
- Page allocation and a kernel heap are available, but paging, virtual memory, protected user address spaces and process isolation are not implemented.
- A fixed 4 MiB physical region is reserved for loading one KX32 program at a time.

## Building native programs

The compiler helper runs on the build host, not inside KIX OS. It uses the host's GCC/G++ toolchain to produce a freestanding 32-bit KX32 program:

    bash scripts/kixcc.sh programs/hello.c build/HELLO.KX
    bash scripts/kixcc.sh programs/hello_cpp.cpp build/HELLOCPP.KX

Copy the generated .KX file to the root of a mounted KIX FAT32 volume, then run it in KIX OS:

    run HELLO.KX
    run HELLOCPP.KX

Programs use include/kix_program.h and the small KixProgramAPI interface (puts, putc, alloc, and free).

**Important execution warning:** KX32 programs execute in ring 0 with the kernel. There is no user-mode isolation, memory protection or process recovery yet. A faulty program can overwrite kernel memory, freeze the machine or crash KIX OS. Run only programs you trust, preferably in Limbo/QEMU with a disposable disk.

The current compiler helper supports simple freestanding C and a limited C++ subset. It does not provide a hosted C library, the C++ standard library, exceptions, RTTI, global constructors or a compiler inside the running OS. A self-hosted compiler and safe user-mode execution are later milestones.

## Build the operating system

On Ubuntu/Debian:

    sudo apt-get update
    sudo apt-get install -y build-essential grub-pc-bin grub-common xorriso dosfstools mtools parted qemu-system-x86
    make

Outputs in build/:

- kernel.elf
- kix-os.iso
- kix-os-usb.img
- HELLO.KX
- HELLOCPP.KX

The USB image is a 512 MiB MBR/FAT32 disk image with GRUB installed and the two sample programs copied to its root directory. The kernel itself accesses that disk through UHCI USB mass storage when a supported controller/device is present, or through ATA PIO when an IDE disk is attached.

## Repository layout

- boot/ — Multiboot entry and GRUB configuration
- kernel/ — Kernel, memory manager, console, keyboard and shell
- drivers/ata/ — ATA PIO block-device backend
- drivers/usb/ — UHCI and USB Mass Storage Bulk-Only driver
- filesystem/ — FAT32 implementation
- editor/ — Nano-style editor
- include/ — KX32 application interface
- programs/ — C and C++ sample applications
- scripts/ — build, KX32 packer and QEMU smoke test
- .github/workflows/ — CI

Made by **khalilxmodz™**
