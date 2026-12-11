# KIX OS

[![KIX OS Build](https://github.com/khalilxmodz-stack/KIX-OS-LC/actions/workflows/build.yml/badge.svg?branch=main)](https://github.com/khalilxmodz-stack/KIX-OS-LC/actions/workflows/build.yml)

**KIX OS** is an experimental, lightweight 32-bit x86 operating system built mainly in C++. It is designed for older BIOS-based computers and aims to provide a small, understandable, open and extensible system with a terminal-first desktop, a native application model and its own development tools.

> **Development snapshot — 11 December 2026 · KIX OS 0.32-dev.** The project is actively evolving. Features listed below describe the current implementation and its limits; they are not a claim of complete hardware compatibility or production readiness.

## Project goals

- Keep the operating system small and responsive on older x86 computers.
- Support a practical legacy PC target, including Pentium 4-class CPUs and systems without a dedicated GPU.
- Keep privileged hardware and memory operations in the kernel while moving user-facing programs into isolated Ring 3 processes.
- Provide a terminal-first workflow with a lightweight blue desktop and useful built-in tools.
- Build a native programming language that becomes the first complete language designed for KIX OS.
- Keep the current operating system offline-first. Networking code may remain in the repository for research, but network initialization and Internet access are disabled in the current boot configuration.

## At a glance

| Area | Current design |
|---|---|
| CPU architecture | 32-bit x86 protected mode |
| Boot | Legacy BIOS, MBR, GRUB 2 and Multiboot 1 |
| Main implementation | C++ kernel; C/C++ Ring 3 applications; x86 Assembly |
| User application model | Separate Ring 3 address spaces and bounded system calls |
| Filesystem | FAT32 |
| Storage | ATA PIO and USB UHCI/EHCI mass-storage |
| Desktop | Terminal-first, blue window manager |
| Graphics | CPU software rendering; no dedicated GPU required |
| Network | Disabled in the current offline-first boot |
| Release label | Read from the single `VERSION` file |

## System architecture

### Kernel and process model

KIX OS currently includes a 32-bit protected-mode kernel, GDT/TSS, IDT exception handling, timer interrupts and an `int 0x80` system-call boundary. Paging provides separate user address spaces, user/kernel permission separation, bounded user-pointer copying and process-owned memory.

The process manager provides round-robin scheduling, process identities and generation-checked handles. Resource Objects track owned resources such as process address spaces, kernel stacks and user heap allocations. User-process faults are intended to terminate the faulty process instead of bringing down the whole operating system.

The long-term architecture is clear: drivers, scheduling, memory management, filesystem primitives and validated system calls stay privileged; applications and language runtimes should execute in Ring 3. Some older or experimental services have not yet completed that migration, as noted in the limitations below.

### Storage and filesystems

- FAT32 support for reading, writing, creating, listing and removing supported files and directories.
- ATA PIO storage.
- USB UHCI and EHCI mass-storage support, including hub enumeration and the supported controller hand-off path.
- Ring 3 applications receive bounded file services rather than direct disk-controller access.
- The desktop File Manager supports file browsing, copy, move, create and delete operations within its current FAT32 limits.

### Input and hardware

- PS/2 keyboard and mouse input.
- USB HID boot keyboard and mouse support through the supported UHCI/EHCI paths.
- Multiple USB mice can contribute pointer input; compatible extended mouse reports may provide wheel data.
- English QWERTY and French AZERTY keyboard layouts, including supported Latin accented input.
- PCI device inventory and a driver framework with registration, start/stop, retry/recovery and resource cleanup paths.

### Desktop and window manager

The desktop uses a terminal-first layout with a blue theme, draggable and resizable windows, minimize/maximize controls, a taskbar, selectable wallpapers and an Apps launcher. It is designed to remain usable on modest hardware.

The window manager hosts both kernel-managed utility windows and independent Ring 3 application surfaces. Closing an independent application window must also stop its owning user process; the process teardown path is tested separately from normal application self-exit.

## Applications and development tools

The repository currently contains the following main applications and tools:

| Application | Purpose |
|---|---|
| Apps Launcher | Browse and start installed applications |
| Task Manager | Inspect and manage processes |
| System Monitor | View basic system and memory information |
| Calculator | Simple desktop calculator |
| File Manager | Browse and manage FAT32 files |
| Nano Editor | Lightweight text editor |
| Assembly Studio | Edit x86 Assembly source in the integrated editor |
| C/C++ Studio | Edit, compile the supported native subset and run Ring 3 programs |
| KIX BASIC Studio | Edit, save and run numbered BASIC programs |
| Paint Studio | Lightweight drawing and PNG export |
| PNG Viewer | Open local PNG images |
| Wallpaper Settings | Select built-in wallpapers or supported PNG backgrounds |
| HTML Viewer | Experimental local HTML viewer; no JavaScript execution |
| Mesh Studio | Edit and preview low-poly 3D meshes |
| KIXGL 3D Lab | Test the CPU-based 3D renderer and world queries |
| KIXGL DevGames | Small 3D scene editor using the KGL scene format |
| KixBoy | Classic Game Boy `.GB` emulator subset |
| DOSBox Lite | Limited 8086 `.COM` and MZ `.EXE` compatibility runner |
| WAV Player | Play supported PCM WAV files |
| Games | Pac-Man and Tetris desktop games |
| Sound tools | PC-speaker effects and supported AC97 PCM playback |

Applications and compatibility layers have different levels of completeness. See [Hardware support and limitations](#hardware-support-and-limitations) before relying on a feature.

## KIX BASIC — the first native text-game language

KIX BASIC is being developed as the **first complete programming language built specifically for KIX OS**, with its own language runtime and editor. Its intended 1.0 scope is deliberately focused:

**KIX BASIC is for text-based games only. It is not a graphics language.** There will be no BASIC graphics statements, drawing API, sprite system or graphical-game framework. Games written in KIX BASIC use text output and keyboard input in the terminal. Other KIX OS tools and applications may use their separate graphics libraries; that is outside BASIC's purpose.

### Current language features

The current numbered-line interpreter includes:

- Numeric variables `A` through `Z` and string variables such as `A$`.
- Numeric arrays and bounded string arrays, declared with `DIM`.
- String assignment, concatenation, display and input.
- Checked 32-bit integer arithmetic, parentheses, exponentiation and arithmetic built-ins including `ABS`, `SGN`, `MIN`, `MAX`, `SQR` and `RND`.
- String/numeric helpers including `LEN`, `ASC`, `VAL`, `INSTR`, `CHR$`, `STR$`, `LEFT$`, `RIGHT$`, `MID$`, `UCASE$`, `LCASE$`, `SPACE$` and `STRING$`.
- Compound numeric and string conditions with `AND`, `OR` and `NOT`; `AND` binds more tightly than `OR`.
- Numeric user-defined single-parameter functions using `DEF FN...`.
- `PRINT`, numeric/string `INPUT`, `LET`, `CLS`, `REM`, `END` and `STOP`.
- `IF ... THEN ... ELSE ...`, including string comparisons.
- `FOR / TO / STEP / NEXT`, `WHILE / WEND`, `GOTO`, `GOSUB` and `RETURN`.
- `DATA`, `READ`, `RESTORE`, `ON ... GOTO` and `ON ... GOSUB`.
- `RANDOMIZE` and bounded pseudo-random values for game logic.
- Simple numeric and string value persistence through `SAVE`, `LOAD`, `SAVE$` and `LOAD$`.

String helpers use one-based positions for `MID$` and `INSTR`. String operations remain bounded by the 64-byte BASIC string limit; `STRING$` is limited by the same output capacity. `INPUT` rejects values that exceed its bounded input buffer instead of silently accepting truncated input. Conditions support simple comparisons joined by `AND` / `OR`, with optional `NOT`; grouped Boolean parentheses are not yet supported. Before execution, the loader checks properly nested `FOR`/`NEXT` and `WHILE`/`WEND` blocks (up to 32 combined levels) and rejects mismatched loop terminators.

Programs have bounded source size, line count, array sizes, call/loop depth and instruction count. Arithmetic overflow and invalid array access are checked.

### Example

```basic
10 CLS
20 PRINT "WELCOME TO KIX BASIC"
30 PRINT "GUESS A NUMBER FROM 1 TO 9"
40 LET SECRET = 7
50 INPUT GUESS
60 IF GUESS = SECRET THEN 100 ELSE 80
80 PRINT "TRY AGAIN!"
90 GOTO 50
100 PRINT "YOU WIN!"
110 END
```

### Open the editor and run a program

- `basic FILE.BAS` — run a numbered BASIC source file.
- `basicstudio [FILE.BAS]` — open KIX BASIC Studio. The default document is `DEMO.BAS`.
- **Ctrl+S** — save the current source.
- **Ctrl+R** — save and run the current source.
- **Ctrl+Q** or **Escape** — close the editor.

Example programs are included in `examples/DEMO.BAS`, `examples/GUESS.BAS` and `examples/BASICTST.BAS`.

### BASIC development status

The language is expanding toward a stable 1.0 specification for terminal text games. The interpreter remains bounded and kernel-resident behind the Ring 3 program API; moving parsing and execution into an isolated Ring 3 runtime is still outstanding. The current release is not declared 1.0 complete. Floating point, structures, pointers, modules/includes and bytecode compilation are not part of the initial text-game specification; they should not be confused with the separate runtime-isolation milestone. BASIC graphics remain intentionally out of scope.

## C, C++ and Assembly

### C/C++ Studio

`cppstudio` opens the Ring 3 C/C++ source editor. It supports saving and running the compiler's current embedded subset. The on-device compiler is a small native x86 code generator, not GCC or Clang and not a complete ISO C or C++ implementation. It currently recognizes a deliberately limited set of entry-point and KIX API operations. The wider freestanding toolchain can be used from the Linux build environment through `scripts/kixcc.sh`.

### Assembly Studio

`asm [FILE.ASM]` opens the Assembly Studio editor for GNU assembler Intel-syntax source. The source editor is shared with Nano but keeps the selected editing mode. The host build helper is `scripts/kixasm.sh`.

## Display and typography

GRUB requests a **1280×720×32 VBE framebuffer first**, then falls back to 1024×768 or 800×600 when the adapter cannot provide 720p. KIX OS reads the actual framebuffer dimensions rather than assuming every machine supports the preferred mode. The 720p RGB32 surface fits inside the kernel's 4 MiB framebuffer-mapping limit. On fallback hardware the system reports the actual mode rather than pretending it is 720p.

The terminal's built-in Latin font is coverage-filtered horizontally and vertically into the 8×12 cell, softening the older pixel-block edges without loading a large asset during startup. The bundled KIX Unifont BMP atlas is loaded only when a non-ASCII glyph is needed; if it is unavailable, the compact built-in font remains available.

## Graphics and game development (outside BASIC)

KIX OS includes a separate CPU-based software renderer for applications that need graphics:

- KIXGL provides triangle submission, depth testing, transforms, camera controls, simple lighting and bounded RGB24 textures.
- Mesh Studio edits low-poly models and previews them with the software renderer. It also supports antialiased wire lines, face visibility, Front/Top/Side views, home-view reset, KXM project save/load and Wavefront OBJ geometry export (`MODEL.OBJ`).
- `kixgl_world.h` provides integer ray/AABB queries, nearest-hit selection and basic AABB collision resolution.
- `raylib.h` is a small KIXRaylib Lite compatibility subset; it is not the upstream raylib library or ABI.
- KIXGL DevGames uses the line-oriented KGL scene format for small 3D experiments.

These tools are separate from KIX BASIC. BASIC remains a text-only game language by design.

## Audio

- PC-speaker tones and bounded sound effects.
- AC97 DMA PCM playback when a supported controller and codec become ready.
- WAV Player supports PCM RIFF/WAVE input, 8- or 16-bit mono/stereo conversion to signed 16-bit stereo.
- Intel HD Audio controllers can be identified in PCI inventory, but an HDA PCM driver is not currently implemented.

## DOSBox Lite and retro compatibility

The `dosbox` command starts a Ring 3 8086 compatibility subset. It supports bounded `.COM` and MZ `.EXE` loading, selected real-mode CPU instructions, a limited set of DOS/BIOS interrupts, basic text output and an initial VGA Mode 13h framebuffer path. This is a KIX OS compatibility implementation, not the upstream DOSBox project, and does not provide complete PC BIOS, DOS, VGA, Sound Blaster or sound-card emulation.

KixBoy targets classic Game Boy `.GB` ROMs with ROM-only/MBC1 support. Game Boy Advance `.GBA`, Game Boy Color and unsupported cartridge mappers are outside its current scope.

## Useful shell commands

| Command | Action |
|---|---|
| `help` | Display the available shell commands |
| `apps` | Open the Apps launcher |
| `windows` / `close` | List open windows / close the focused or topmost window |
| `basic FILE.BAS` / `basicstudio` | Run BASIC / open BASIC Studio |
| `cppstudio` | Open C/C++ Studio |
| `asm FILE.ASM` | Open Assembly Studio |
| `nano FILE.TXT` | Open Nano |
| `taskmgr` / `monitor` | Open Task Manager / System Monitor |
| `files` / `paint` / `calc` | Open File Manager / Paint / Calculator |
| `mesh` / `kixgl` / `devgames` | Open 3D tools |
| `gameboy ROM.GB` | Select and run a Game Boy ROM |
| `dosbox` | Open DOSBox Lite |
| `sound` / `wav` / `audio status` | Open sound tools / inspect audio status |
| `mem` / `uptime` | Display memory / system uptime |
| `keymap en` / `keymap fr` | Select English / French keyboard layout |
| `pci` / `drivers` | Inspect PCI devices / registered drivers |
| `drivertest` / `proctest` | Run driver/process lifecycle tests |
| `memory` / `uptime` | Display memory / system uptime |
| `reboot` / `halt` | Restart or halt the machine |

Some commands and applications depend on a mounted FAT32 volume and a supported framebuffer.

## Building KIX OS

The repository includes an automated GitHub Actions build for 32-bit BIOS images. The workflow builds the kernel, ISO and FAT32 USB image, then runs QEMU tests for boot, storage, USB controller paths, USB HID, process isolation and lifecycle, Ring 3 applications, editors, BASIC, audio, graphics and compatibility tools.

### Build on Ubuntu 24.04

Install the build dependencies:

```sh
sudo apt-get update
sudo apt-get install -y build-essential grub-pc-bin grub-common xorriso \
  dosfstools mtools parted qemu-system-x86 ccache
```

Build:

```sh
sudo env BUILD_JOBS=2 scripts/build.sh
```

The main outputs are:

- `build/kix-os.iso` — bootable ISO image.
- `build/kix-os-usb.img` — bootable FAT32 USB disk image.
- `build/*.KX` — packed Ring 3 applications.
- `build/*.KO` — built kernel modules, when included.
- `build/KIXUNI.KXF` — optional Unicode glyph map generated from GNU Unifont 18.0.02.

The `VERSION` file is the single release-label source. The build injects it into the kernel and GRUB menu entries. `BUILD_JOBS` accepts values from 1 to 4.

## Hardware support and limitations

### Intended target

- 32-bit Intel-compatible x86 systems; Pentium 4 is a design target.
- Legacy BIOS and MBR boot.
- A practical target of approximately 1–2 GiB RAM.
- FAT32 on supported ATA or USB mass-storage hardware.
- No dedicated GPU required; the current renderer is software-based.

### Known limitations

- **UEFI:** UEFI boot is not currently provided; use Legacy BIOS/CSM.
- **USB 3.x:** UHCI and EHCI support is implemented; no xHCI/USB 3.0 driver is included.
- **HID:** USB boot keyboard/mouse reports are supported; arbitrary vendor-defined HID report descriptors are not implemented.
- **Audio:** AC97 PCM depends on hardware compatibility; Intel HDA PCM is not yet implemented. PC speaker is the fallback.
- **Graphics:** KIXGL is CPU software rendering, not hardware OpenGL. Programmable shaders, hardware acceleration and Vulkan are not provided.
- **Unicode:** The bundled Unifont BMP atlas is coverage-resampled for smoother terminal glyph edges. Rendering covers the Basic Multilingual Plane; Arabic shaping, bidirectional layout, supplementary planes and general complex-script input are not implemented.
- **HTML:** HTML Viewer is experimental and does not execute JavaScript.
- **DOS:** DOSBox Lite is a limited compatibility subset, not a complete DOS/PC emulator.
- **Game Boy:** Current support focuses on classic `.GB` ROMs and ROM-only/MBC1 cartridges.
- **Networking:** Network initialization and Internet access are disabled in the current offline-first boot.
- **BASIC:** The runtime is still kernel-resident and integer-focused. Its source, input buffers, string operations, DATA table, arrays and control-flow stacks are bounded; floating point, structures, pointers, modules and bytecode compilation are outside the initial text-game specification. Graphics are intentionally excluded.
- **Hardware coverage:** A physical-computer boot has been reported by the maintainer, but devices and controllers must still be validated model by model. A successful QEMU run does not guarantee compatibility with every real machine.

## Project roadmap

1. Stabilize the shared window/application lifecycle and process cleanup.
2. Expand KIX BASIC toward a documented, tested 1.0 language specification for text-based games.
3. Move the BASIC parser and runtime into a bounded Ring 3 process.
4. Continue process isolation, fault recovery, driver lifecycle and FAT32 reliability work.
5. Improve supported device compatibility without sacrificing the low-resource target.
6. Keep the build/test loop reproducible through GitHub Actions and QEMU.

## Repository layout

| Path | Contents |
|---|---|
| `.github/workflows/` | Automated build and QEMU validation |
| `boot/` | Multiboot assembly entry and GRUB configuration |
| `drivers/` | ATA, USB, audio and experimental network drivers |
| `filesystem/` | FAT32 implementation |
| `kernel/include/`, `kernel/src/` | Kernel interfaces and implementation |
| `editor/` | Shared Nano/Assembly editor implementation |
| `programs/` | Ring 3 applications, C/C++ Studio and BASIC Studio |
| `examples/` | BASIC, KGL, HTML and C/C++ sample programs |
| `include/` | Public Ring 3 APIs and graphics/audio interfaces |
| `scripts/` | Build, packaging, compiler and test helpers |
| `assets/` | Wallpapers, test assets and font licence |

## Contributing and project direction

KIX OS is an experimental learning and systems-development project. Changes should preserve the lightweight BIOS/x86 target, use bounded interfaces, avoid unnecessary Ring 0 complexity, include failure-path cleanup and add regression tests for new behavior. New user-facing features should run in Ring 3 whenever the required system services exist.

The operating system is evolving. Please use the current source and CI results as the definitive implementation reference; this README documents the intended architecture and the currently implemented scope, including known gaps.

---

**Made by khalilxmodz™**
