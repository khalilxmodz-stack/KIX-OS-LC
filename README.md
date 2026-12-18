# KIX OS LC

KIX OS LC is a lightweight 32-bit x86 operating-system project for Legacy BIOS PCs. This edition keeps the user-facing workspace focused on two applications: **File Manager** and **Nano Editor**.

Nano now edits C source/header files with C syntax highlighting and a **Run** button for `.C` files. The upstream TinyCC compiler is included as a Ring 3 application and compiles source in memory; compiled user code is executed in the isolated compiler process without conversion into KX32.

## Included applications

### File Manager

- Browse and manage FAT32 files and directories.
- Preview ordinary files.
- Open `.C`, `.H`, and `.TXT` files in Nano.
- Create, copy, move, and delete files.

### Nano Editor

- Edit and save text files on the mounted FAT32 volume.
- Run C source directly from the title bar; Ctrl+R is also supported.
- Open C source files (`.C`) and C headers (`.H`).
- C syntax highlighting for language keywords and types, standard-library calls, strings, character literals, numbers, preprocessor lines, and comments.
- Keyboard editing, save, and close controls.

Nano's existing GUI is used; no separate editor application is added.

## TinyCC C compiler

This build vendors the real upstream TinyCC compiler source, pinned to commit `3d75aa81765c1231b00a54249e3febb3619f0fb0`, and builds its i386 `libtcc` into a KIX Ring 3 application.

### Run C from Nano

1. Open a `.C` source file in Nano.
2. Press **Run** in the editor title bar.
3. Nano saves the current file and passes its root FAT32 filename to `TCC.KX`.
4. The TinyCC app reads the source, compiles it using `tcc_compile_string`, links the upstream i386 `libtcc1.a` helpers, and relocates the generated machine code in memory.
5. TinyCC calls the compiled `main()` from its own isolated Ring 3 process and displays compiler output, program output, and the return code.

The C source is **not** wrapped in KX32 and is not converted to a KX32 executable. `TCC.KX` is the compiler application container only; the user's compiled C code is generated and executed in memory by TinyCC.

### Runtime and standard headers

- TinyCC targets 32-bit x86/i386. On KIX, `long double` is configured to use 64-bit precision (the same as `double`) to match the freestanding soft-float runtime.
- The compiler runs as a separate Ring 3 process.
- KIX supplies a bounded C runtime for memory allocation, console output, and read-only FAT32 file access.
- Common headers such as `stdio.h`, `stdlib.h`, `string.h`, `stdint.h`, `math.h`, `ctype.h`, and `time.h` are copied to the FAT32 root.
- The in-memory compiler uses a fixed 3.5 MiB compiler arena and the process's 4 MiB user heap. Very large translation units or programs that require unsupported host OS APIs/shared libraries are not supported.
- The current KIX C runtime is freestanding and intentionally does not provide POSIX, dynamic linking, a full libc, or arbitrary file writes from compiled user programs.

The kernel also supports static 32-bit x86 ELF executables (ET_EXEC, EM_386) through the separate `run FILE.ELF` command. That capability is independent of Nano's in-memory TinyCC Run path.

TinyCC upstream source and license: <https://github.com/TinyCC/tinycc>. The upstream LGPL license and the libtcc1 linking-exception notice are preserved under `third_party/tinycc/`.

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
tcc FILE.C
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
- `build/TCC.KX` (TinyCC Ring 3 compiler app)
- `build/libtcc1.a` (upstream i386 arithmetic/runtime helpers)
- `build/HELLO.ELF` (native ELF32 test program)
- `build/KIXUNI.KXF`
- `build/kix-os.iso`
- `build/kix-os-usb.img`

The FAT32 USB image contains File Manager, Nano Editor, the TinyCC app and its i386 runtime archive, the compiler's C headers, and `TCCHELLO.C` test source. System apps such as TinyCC itself use KX32 packaging; **user C code is compiled and executed directly in memory by TinyCC and is never converted to KX32**.

## Hardware target

The primary target is a modest Legacy BIOS x86 PC. A practical test baseline is a Pentium 4-class processor with 32-bit protected-mode support, 1–2 GiB RAM, and USB storage. Actual compatibility depends on chipset, VBE framebuffer support, USB controller, and storage device.

## Testing

GitHub Actions builds the BIOS ISO and FAT32 USB image and runs QEMU checks for boot, FAT32 access, input, memory management, paging, resources, process lifecycle, drivers, Nano C-file editing, TinyCC compile/run in Ring 3, static ELF32 execution, and File Manager operation.

## License and notices

See the repository license and individual asset notices. The Unifont license notice is in `assets/UNIFONT-OFL-1.1.txt`.
