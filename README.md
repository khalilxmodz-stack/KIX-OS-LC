# KIX OS LC

KIX OS LC is an independent, lightweight 32-bit x86 operating-system project for legacy BIOS PCs. This edition is deliberately focused on three user-facing tools: **File Manager**, **Nano Editor**, and the **KIX HolyC compiler**.

## Included applications

- **File Manager** — browse FAT32 directories, preview ordinary files, and open `.HC` / `.TXT` files in Nano.
- **Nano Editor** — edit and save text files. A `.HC` file enables HolyC syntax highlighting and displays a **Run** button.
- **KIX HolyC Compiler** — compile the supported KIX HolyC subset into native KX32 Ring 3 executables and start them as isolated processes.

Other application source files, demo applications, and their executable binaries have been removed from this edition. Shared kernel code for storage, input, graphics, and diagnostics remains part of the OS.

## HolyC quick start

1. Boot KIX OS from the BIOS USB image.
2. Open **File Manager** and select a `.HC` file, or type `nano HELLO.HC`.
3. Edit the source and press **Ctrl+S** to save.
4. Press **Run** in Nano, or type `holyc HELLO.HC` in the shell.
5. The compiler writes `HELLO.KX` to the current FAT32 directory and starts it in Ring 3.

Example file (`HELLO.HC`):

```c
U0 Main() {
    Print("Hello from KIX HolyC!\n");
    Print("This program is running in Ring 3.\n");
}
Main;
```

### Supported KIX HolyC subset

This first compiler release is a **small KIX-specific HolyC subset**, not a complete TempleOS/HolyC implementation. It accepts one parameterless `Main` function with a `U0`, `I64`, `I32`, or `U32` return type spelling, and supports:

- `Print("text");`, `PutS("text");`, or a bare string-literal statement.
- `PutChar('A');` and `PutChar(65);`.
- `Sleep(ticks);` and `Yield();`.
- `return;`.
- C-style `//` and `/* ... */` comments.
- String escapes `\\n`, `\\r`, `\\t`, `\\0`, `\\\\`, and `\"`.

The compiler emits 32-bit x86 machine code that uses the KIX program ABI. Generated programs use the validated KX32 executable format and run in an isolated Ring 3 process. General expressions, variables, structs, pointers, loops, conditionals, multiple functions, inline assembly, and TempleOS-specific runtime APIs are not implemented; unsupported syntax is rejected.

## System architecture

- 32-bit x86 Protected Mode, Legacy BIOS and GRUB Multiboot 1 boot.
- Freestanding C++17 kernel and x86 Assembly entry / interrupt code.
- Paging and a supervisor-only kernel address space.
- Ring 3 processes, round-robin scheduling, system calls, and process/resource teardown.
- FAT32 filesystem for removable USB storage and ATA-backed media.
- PS/2 input, USB UHCI/EHCI HID and storage, ATA PIO, and AC97 driver code.
- Framebuffer GUI with VGA text fallback.
- Shell commands and built-in diagnostics for memory, paging, drivers, filesystem, and processes.

## Shell commands

```text
help
files
nano [FILE.HC]
holyc FILE.HC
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
- `build/HOLYC.KX`
- `build/KIXUNI.KXF`
- `build/kix-os.iso`
- `build/kix-os-usb.img`

The USB image contains only File Manager, Nano Editor, the HolyC compiler, the Unifont font atlas, and the `HELLO.HC` example.

## Hardware target

The primary target is a modest Legacy BIOS x86 PC. A practical test baseline is a Pentium 4-class processor with 32-bit protected-mode support, 1–2 GiB RAM, and USB storage. Actual compatibility depends on chipset, VBE framebuffer support, USB controller, and storage device.

## Testing

GitHub Actions builds the BIOS ISO and FAT32 USB image and runs QEMU checks for boot, FAT32 access, input, memory management, paging, resources, process lifecycle, drivers, Nano, File Manager, and HolyC compile/run.

## License and notices

See the repository license and individual asset notices. The Unifont license notice is in `assets/UNIFONT-OFL-1.1.txt`.
