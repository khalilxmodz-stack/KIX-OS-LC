# KIX OS

**KIX OS** is a custom, open and extensible 32-bit x86 operating system written primarily in C++, with a small amount of Assembly for CPU entry and interrupt handling.

## Project vision — permanent long-term direction

KIX OS is intended to run on **weak and older computers**, remain **extremely fast and lightweight**, and stay open for deep modification and extension. The system should not impose artificial limits on what can be built for it: users should be able to change system components, add features, create tools, and extend the operating system while it is running where the architecture safely permits it.

The intended desktop is deliberately minimal:

- A beautiful, simple **blue background**.
- A **terminal-first interface** where nearly all configuration, development, system management and daily work happen through the terminal.
- Only a small number of graphical components where they genuinely improve usability.
- Low idle resource use; optional features should not become mandatory background services.

The long-term platform may grow to include graphics and application technologies such as **OpenGL, Vulkan, and Java/JVM**, provided the required hardware drivers and runtime layers can be implemented without sacrificing the lightweight core. These are future optional capabilities, not current features or minimum dependencies.

This vision is a permanent design constraint for future KIX OS work: **lightweight first, fast first, open and extensible by design**. Do not turn KIX OS into a heavy desktop environment just to add a GUI.

## Target hardware and boot

- Intel Pentium 4 and compatible 32-bit x86 CPUs
- Legacy BIOS, MBR and GRUB 2 Multiboot 1
- A practical target of 1–2 GiB installed RAM; the current direct-mapped allocator uses the first 1 GiB
- VGA text console and polled PS/2 keyboard
- FAT32 storage via supported USB or ATA devices
- No dedicated graphics card required

## KIX OS 0.7-dev

- Freestanding 32-bit C++ kernel with Multiboot entry assembly
- Own GDT with kernel/user segments and a 32-bit TSS
- IDT exception, timer and system-call gates
- 100 Hz PIT timer and round-robin process scheduling
- Hardware paging enabled with supervisor-only 4 MiB identity mappings for the first GiB
- Separate process page directories with user-accessible code, heap, API and stack mappings
- Ring 3 program entry and int 0x80 system calls
- User API trampolines for putc, puts, alloc and free
- Process table with up to 8 slots, ready/running/exited states, spawn, kill and reap
- Service registry with start/stop callbacks and a built-in uptime service
- Physical page allocator and kernel heap
- USB 1.1 UHCI + Bulk-Only Transport, ATA PIO LBA28, FAT32 and Nano-style editor
- KX32 C/C++ sample programs built by the host-side kixcc.sh helper
- GitHub Actions build, QEMU boot and user-program smoke tests

## Terminal commands

- run NAME.KX — create and run a program in Ring 3
- spawn NAME.KX — create a ready process without immediately scheduling it
- runall — schedule all ready processes in round-robin order
- ps — list known processes
- kill PID — stop a process that is waiting to run
- service list
- service start NAME
- service stop NAME
- uptime

Existing storage and editor commands include ls, cd, pwd, mkdir, touch, cat, rm and nano.

## Memory and process model

- Page size: 4 KiB.
- The kernel uses supervisor-only identity mappings for physical addresses below 1 GiB, using x86 4 MiB pages (PSE).
- Process virtual addresses from 1 GiB to 2 GiB are reserved for user mappings. Each process receives its own page directory and code, heap, API and stack page tables.
- Physical allocations are currently kept in the first 1 GiB so the kernel can access frames through its direct identity map.
- User pointers passed to the puts syscall are checked against the calling process's present user pages.
- Ring 3 processes cannot access the supervisor-only kernel identity map.
- The process scheduler is PIT-driven and uses a simple round-robin policy.
- The service manager is a callback registry; the built-in uptime service counts timer ticks.

## Building native programs

The compiler helper runs on the build host, not inside KIX OS. It uses the host GCC/G++ toolchain to produce a freestanding 32-bit KX32 image:

    bash scripts/kixcc.sh programs/hello.c build/HELLO.KX
    bash scripts/kixcc.sh programs/hello_cpp.cpp build/HELLOCPP.KX

Copy the generated .KX file to the root of a mounted KIX FAT32 volume, then use:

    run HELLO.KX

Programs keep the small KixProgramAPI interface (putc, puts, alloc and free). The API is mapped into each process and its call stubs enter the kernel through the Ring 3 system-call gate.

## Important limitations

This is an actively developed hobby operating system, not a production-secure general-purpose OS.

- Current paging uses 4 MiB PSE kernel mappings and 4 KiB user mappings; there is no PAE, NX, SMEP/SMAP, copy-on-write or demand paging.
- The physical allocator currently manages only the first 1 GiB to keep kernel frame access simple and fast.
- The KX32 loader supports a small flat executable format, not ELF dynamic linking, shared libraries or a hosted C/C++ runtime.
- The C/C++ compiler helper still runs on the build host. A self-hosted compiler is a future milestone.
- The process table is limited to 8 entries and each process image is limited to 4 MiB.
- User heap allocation is page-granular and limited to a 4 MiB virtual arena per process.
- Services are lifecycle callbacks, not yet independent daemon processes.
- USB currently targets UHCI 1.1 mass-storage devices; OHCI, EHCI, xHCI and USB hubs are not implemented.
- ATA is polling PIO with LBA28; DMA and LBA48 are not implemented.
- FAT32 uses 8.3 short names; VFAT long filenames, Unicode names and journaling are not implemented.
- The GUI, OpenGL, Vulkan and Java/JVM are future optional projects and are not implemented in this development build.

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

The USB image is a 512 MiB MBR/FAT32 disk image with GRUB and both sample programs in its root directory.

## Repository layout

- boot/ — Multiboot entry and GRUB configuration
- kernel/include/ — kernel interfaces
- kernel/src/ — kernel, paging, architecture, process and service managers
- drivers/ — USB UHCI and ATA drivers
- filesystem/ — FAT32 implementation
- editor/ — Nano-style editor
- include/ — KX32 application interface
- programs/ — C and C++ samples
- scripts/ — build, compiler helper, packer and QEMU test
- .github/workflows/ — CI

Made by **khalilxmodz™**
