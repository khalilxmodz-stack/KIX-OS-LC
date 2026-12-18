# KIX OS LC

KIX OS LC is a lightweight 32-bit x86 operating-system project for Legacy BIOS PCs. This edition keeps the user-facing workspace focused on two applications: **File Manager** and **Nano Editor**.

> **C toolchain status:** Nano edits C source and header files and provides C syntax highlighting. TinyCC has **not** yet been ported into the running OS, and the C **Run** action is not available in this revision. This build does not claim to compile or execute user C programs.

## Included applications

### File Manager

- Browse and manage FAT32 files and directories.
- Preview ordinary files.
- Open `.C`, `.H`, and `.TXT` files in Nano.
- Create, copy, move, and delete files.

### Nano Editor

- Edit and save text files on the mounted FAT32 volume.
- Open C source files (`.C`) and C headers (`.H`).
- C syntax highlighting for language keywords and types, standard-library calls, strings, character literals, numbers, preprocessor lines, and comments.
- Keyboard editing, save, and close controls.

Nano's existing GUI is used; no separate editor application is added.

## C and TinyCC

The intended compiler integration is the upstream **Tiny C Compiler (TinyCC)** targeting 32-bit x86.

The required design is:

1. Nano saves the active `.C` file.
2. TinyCC parses and compiles standard C source.
3. TinyCC writes a native 32-bit x86 ELF executable, **not a KX32/K32 file**.
4. KIX validates and loads the ELF image into an isolated Ring 3 process.
5. The process receives the KIX program API for output and system services.

The kernel now accepts static 32-bit x86 ELF executables (ET_EXEC, EM_386) as well as the existing KX32 system-app container. Dynamic ELF interpreters and shared-library execution are not supported. The in-OS TinyCC runtime port and Nano Run action are still not available in this revision; no fake Run button or fallback C-to-KX32 conversion is included.

TinyCC upstream source and license: <https://github.com/TinyCC/tinycc> (GNU LGPL; see the upstream COPYING file).

## System architecture

- 32-bit x86 Protected Mode with Legacy BIOS and GRUB Multiboot 1 boot.
- Freestanding C++17 kernel and x86 Assembly entry/interrupt code.
- Paging and a supervisor-only kernel address space.
- Ring 3 processes, round-robin scheduling, system calls, and process/resource teardown.
- FAT32 filesystem for removable USB storage and ATA-backed media.
- PS/2 input, USB UHCI/EHCI HID and storage, ATA PIO, and AC97 driver code.
- Framebuffer GUI with VGA text fallback.
- Shell commands and diagnostics for memory, paging, drivers, filesystem, and processes.

## Shell commands

```text
help
files
nano [FILE.C]
ls [PATH]
cd [PATH]
pwd
mkdir NAME
touch NAME
cat NAME
rm NAME
mem
heaptest
pmmtest
vmtest
restest
proctest
fattest
drivers
pci
mouse stats
mouse test
keymap en|fr
reboot
halt
```

## Build prerequisites

The build targets Ubuntu 24.04 / GitHub Actions and uses GCC/G++ with 32-bit compilation support, GNU binutils, GRUB PC tools, xorriso, dosfstools, parted, util-linux loop devices, Python 3, curl, gzip, and the Unifont font source.

Build locally:

```bash
chmod +x scripts/build.sh
sudo scripts/build.sh
```

The build creates:

- `build/kernel.elf`
- `build/FILES.KX`
- `build/NANO.KX`
- `build/HELLO.ELF` (native ELF32 test program)
- `build/KIXUNI.KXF`
- `build/kix-os.iso`
- `build/kix-os-usb.img`

The FAT32 USB image contains the File Manager, Nano Editor, Unifont font atlas, and `HELLO.C` source example. The Ring 3 system applications continue to use the OS's existing KX32 application packaging; that is separate from the planned format for user-compiled C programs.

## Hardware target

The primary target is a modest Legacy BIOS x86 PC. A practical test baseline is a Pentium 4-class processor with 32-bit protected-mode support, 1–2 GiB RAM, and USB storage. Actual compatibility depends on chipset, VBE framebuffer support, USB controller, and storage device.

## Testing

GitHub Actions builds the BIOS ISO and FAT32 USB image and runs QEMU checks for boot, FAT32 access, input, memory management, paging, resources, process lifecycle, drivers, Nano C-file editing, static ELF32 execution, and File Manager operation.

## License and notices

See the repository license and individual asset notices. The Unifont license notice is in `assets/UNIFONT-OFL-1.1.txt`.
