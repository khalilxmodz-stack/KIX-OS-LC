# KIX OS

**KIX OS** is a lightweight, open and extensible 32-bit x86 operating system written mainly in C++, with standalone C/C++ applications executing in Ring 3. The release label is stored once in `VERSION`; the build injects it into the kernel and substitutes it into the GRUB menu.

> **Development snapshot — 10 December 2026 · KIX OS 0.32-dev.** KIX OS has successfully booted on a real physical computer (maintainer-reported hardware milestone). The project remains experimental and under active development; this milestone does not mean every device, driver or feature is fully supported. This line also adds cached KIXGL transforms and incremental triangle rasterization, optional perspective-correct textures, Ring 3 desktop viewers and games, a bottom-bar RTC clock, and an initial MZ EXE / BIOS Mode 13h DOSBox compatibility layer.

## Current highlights

- Legacy BIOS / MBR boot using GRUB 2 and Multiboot 1.
- 32-bit protected-mode kernel, GDT/TSS, IDT exceptions, timer interrupts and int 0x80 system calls.
- Paging with separate user address spaces, read-only user code/API mappings, bounded user-pointer copies and process-owned memory.
- Process handles with generation checks, Resource Objects, owner-aware cleanup and failure-injection tests.
- FAT32 storage, ATA PIO, USB UHCI/EHCI mass-storage, and a read-only PCI/MMIO capability probe for xHCI controllers and USB 3.x Supported Protocol capabilities. xHCI device enumeration and USB 3 storage/HID transfers are not implemented yet. PS/2 mouse and USB HID boot keyboard/mouse support remain available through UHCI/EHCI. Multiple USB mice can contribute motion/buttons; compatible extended mouse reports may provide wheel data. Keyboard layouts are selectable between English QWERTY and French AZERTY; accented French input is stored as UTF-8 in the shell, Nano and C++ Studio.
- Blue, terminal-first desktop with draggable, resizable and minimizable windows; the Apps launcher accepts Enter, numeric shortcuts, keypad Enter/digits and EN/FR AZERTY number-row shortcuts.
- Ring 3 GUI surfaces with per-frame dimensions up to **320×240 RGB24**; the window manager scales the image to fit the application window while preserving aspect ratio.
- Bounded Ring 3 file copy/move, PC-speaker effects and multi-controller AC97 DMA PCM output; expanded DOSBox Lite 8086 .COM runner, WAV player and KIXGL DevGames.
- Ring 3 Mesh Studio, KIXGL 3D Lab with cached transforms, incremental triangle rasterization, optional perspective-correct textures and backface culling, software triangle demo and KixBoy/Game Boy emulator.
- `kixgl_world.h` ray/AABB picking, nearest-hit queries and minimum-penetration AABB collision resolution; `raylib.h` provides the KIXRaylib Lite software-rendering subset: camera control, textured KIXGL buffers, triangles, cubes, planes, low-poly spheres, AABB checks and ray-vs-box queries. It validates vertex ranges and is not the upstream raylib ABI.
- Ring 3 C/C++ Studio (`cppstudio`), a `kix_cpp_runtime.hpp` utility layer, and a validated Ring 3 process-spawn API for launching compiled `.KX` C/C++ programs from the editor.
- Paint Studio, Ring 3 Nano editor, Ring 3 PNG Viewer, Wallpaper Settings, HTML Viewer and Pac-Man/Tetris Games, plus Assembly Studio and KIX BASIC.
- Local account name/password support and selectable desktop wallpapers.
- Offline-first runtime: networking sources are retained for research, but network initialization and Internet access are disabled in the current boot configuration.

## Mesh Studio and KIXGL

The desktop can load `KIXUNI.KXF`, a compact KIX glyph-map generated from GNU Unifont 18.0.02. Boot checks that the file is present but defers its 2.3 MiB read until the first non-ASCII output or the `fonttest` command, keeping initial startup fast. The loader validates offsets, counts, sorted Unicode code points and glyph ranges before activating the atlas. UTF-8 output is decoded to Unicode Basic Multilingual Plane (Plane 0) glyphs and rendered into the existing 8×12 terminal cell. If the font file is absent or invalid, the original Basic Latin 8×8 fallback remains available. The build uses Unifont under the SIL Open Font License 1.1; see `assets/UNIFONT-OFL-1.1.txt`.

Mesh Studio is a standalone Ring 3 program (MODEL3D.KX), not a kernel-resident editor. It uses the shared KIXGL software renderer for filled triangle meshes, perspective projection, depth testing and lighting. It supports eight primitives (cube, pyramid, octahedron, cylinder, sphere, plane, cone and low-poly torus), per-vertex sculpting and palette painting, whole-model scaling, optional five-unit snapping, bounded undo/redo history, validated `MODEL.KXM` import/export and editable directional/point lighting. Loading parses into a temporary mesh, validates counts and indices, and replaces the active model only after the complete file is accepted.

### Editor controls

| Input | Action |
|---|---|
| 1–8 | Cube, pyramid, octahedron, cylinder, sphere, plane, cone or low-poly torus |
| Arrow keys / Q / E | Orbit the model |
| Mouse right-drag | Orbit the model; in Preview, look around |
| Mouse left-drag | Move a selected vertex along the active axis |
| Tab | Select the next vertex |
| X / Y / Z, then A / D | Choose an axis and move the selected vertex |
| C, [ / ] | Toggle vertex painting and choose a palette color; outside paint mode, [ / ] scale the whole mesh |
| W / G / H | Wireframe, grid and axes |
| Space | Toggle automatic rotation |
| + / - | Zoom |
| L | Enter or leave light-edit mode |
| In light mode: arrows, X/Y/Z, A/D, Q/E | Move the light |
| T | Switch between directional and point light |
| K | Enable or disable lighting |
| In light mode: + / - | Change light intensity |
| In light mode: [ / ] | Change ambient light |
| P | Enter/leave free-camera Preview |
| In Preview: W/A/S/D, Q/E, arrows | Move and look around |
| S / O | Save MODEL.KXM / load a validated MODEL.KXM file |
| U / Y | Undo / redo mesh edits |
| N | Toggle five-unit vertex snapping |
| Esc | Exit Mesh Studio (or leave Preview first) |

KIXGL exposes a small OpenGL-style API for Ring 3 programs: triangle and convex polygon fan submission, depth testing, model rotation, camera positioning, zoom, directional and point lights, ambient contribution and nearest-sampled RGB24 textures (128×128 maximum). Rotation and camera trigonometry are cached until angles change; triangle edge functions advance incrementally across each scanline instead of being recomputed for every pixel. Perspective-correct texture interpolation and backface culling are optional switches, preserving a low-cost affine path on weak CPUs. Mesh Studio still caps continuous updates near 30 FPS; actual performance depends on CPU and scene complexity. It is a software renderer, not hardware OpenGL; it does not claim Vulkan support.

`kixgl_world.h` adds integer-only world queries: ray-vs-AABB intersection (Q10 directions), nearest hit among collider arrays, AABB overlap, translation and minimum-penetration-axis collision resolution. The `kixgl` command opens a Ring 3 test scene that exercises texturing, raycasting and collision. `raylib.h` is a deliberately small KIXRaylib Lite compatibility layer; it is not the upstream raylib library or ABI.

## KIXGL DevGames and the KGL language

KIXGL DevGames (KIXGLDG.KX) is a Ring 3 3D game workshop built on the KIXGL software renderer. It includes a small source editor, bounded FAT32 KGL loading/saving, live 3D preview, camera controls, cubes and low-poly pyramids, depth testing and simple directional lighting. Graphics are CPU-rendered and intentionally low-detail for older computers.

Launch with `devgames` (or `kgl`). It opens `DEMO.KGL`. In the editor, arrows move the cursor, Backspace deletes, Enter inserts a line, **Ctrl+S** saves, **Ctrl+O** cycles KGL files and **Ctrl+R** runs. In preview, **E** returns to the editor, arrows look around, WASD moves, + / - changes zoom and 1–7 plays sound effects.

KGL v1 is line-oriented:

~~~text
KGL 1
CLEAR 12 22 38
CAMERA 0 0 -250 0 0 180
LIGHT 55 90 120 220
AMBIENT 48
SPIN 0 1 0
CUBE 0 0 20 66 75 185 250
PYRAMID 112 -8 28 42 245 160 72
SOUND 1
~~~

`CLEAR` sets RGB background, `CAMERA` sets position / yaw / pitch / zoom, `LIGHT` and `AMBIENT` set simple lighting, `SPIN` sets rotation, and `CUBE` / `PYRAMID` add low-poly objects. `SOUND 1..7` plays shared game effects; `TONE 880 5` plays a bounded tone. Source is capped at 2 KiB and scenes at 12 objects. The interpreter and editor run in Ring 3 without direct hardware access.

## Ring 3 application migration

**The architecture target is to run every user-facing application as an isolated Ring 3 process.** Kernel mode remains responsible for privileged work such as drivers, memory management, filesystem operations, the scheduler, system calls and the window-server boundary.

The following graphical programs run as Ring 3 KX32 applications:

- Mesh Studio (MODEL3D.KX)
- 3D Lab (CUBE3D.KX)
- KIXGL triangle demo (GLTRI.KX)
- KIXGL texture / raycast / collision lab (KIXGLAB.KX)
- C++ Studio source editor (CPPEDIT.KX)
- KixBoy (KIXBOY.KX)
- Calculator (CALC.KX), File Manager (FILES.KX), Paint Studio (PAINT.KX), PNG Viewer (PNGVIEW.KX), Wallpaper Settings (WALLPAP.KX), HTML Viewer (HTMLVIEW.KX) and Games (GAMES.KX), using bounded Ring 3 filesystem, image and GUI calls.

The launcher itself remains kernel-managed, but PNG Viewer (`PNGVIEW.KX`), Wallpaper Settings (`WALLPAP.KX`), HTML Viewer (`HTMLVIEW.KX`) and Pac-Man/Tetris (`GAMES.KX`) own their windows, drawing loops and input handling in Ring 3. PNG parsing, chunk validation, CRC checking, DEFLATE decompression, row filters and RGB conversion run inside the isolated PNG Viewer process. It reads compressed bytes through bounded FAT32 `file_read`; the kernel never parses PNG chunks or attacker-controlled compressed streams. Both programs use the same Ring 3 decoder: PNG Viewer handles opened images, while Wallpaper Settings decodes its four bundled picture choices locally before calling the wallpaper syscall. The kernel accepts only a bounded RGB24 buffer; no PNG or DEFLATE parser remains in Ring 0.

Third-party and experimental KX32 programs are loaded into their own address spaces. A program fault should terminate that process rather than execute the program in Ring 0. The kernel still owns the framebuffer and validates each GUI frame, keyboard event, mouse query and file operation at the syscall boundary.

## Ring 3 file and audio services

Ring 3 applications have bounded file copy/move and PC-speaker services. File copy/move accepts root-directory FAT32 8.3 filenames, copies files up to 64 KiB, refuses an existing destination, and removes the source only after a successful destination write. Directory traversal and direct hardware I/O are not exposed to applications. The PC-speaker service accepts only 80–4000 Hz tones for 1–300 timer ticks; the kernel stops a tone on timeout, explicit stop, process exit or user-process fault. On systems with a ready AC97 codec, Ring 3 programs can submit bounded 16-bit stereo PCM blocks (32 KiB maximum per call) to the kernel-owned DMA playback engine. AC97 initialization now scans every PCI AC97 controller until it finds a codec that becomes ready, enables variable-rate PCM when the codec advertises it, and otherwise uses the fixed 48 kHz mode. `wav` accepts PCM RIFF/WAVE, 8- or 16-bit mono/stereo and converts it to signed 16-bit stereo before playback. `audio status` reports AC97 availability and the PC-speaker fallback. Intel HD Audio controllers are identified in PCI inventory, but an HDA PCM driver is not yet implemented; the PC speaker remains the basic fallback.

File Manager supports scrolling plus C (copy) and V (move). It creates a non-overwriting sibling name such as COPY001.TXT or MOVE001.TXT. It currently copies files, not whole directories. Paint adds a circle tool and adjustable brush width. Its PNG exporter streams rows directly from the canvas rather than keeping a second full raw-image buffer; flood fill marks pixels when queued, removing its separate visited map. These changes reduce Paint's static working data by roughly 42 KiB and make the 2× canvas presentation use direct framebuffer writes.

Mesh Studio now sleeps while idle, redraws after input or scene changes, and caps continuous preview/rotation updates at about 30 frames per second. This avoids repainting the software-rendered scene on every idle poll.

## C++ Studio and runtime foundation

`cppstudio` opens a Ring 3 C/C++ Studio. **Ctrl+O** switches between `MAIN.CPP` and `MAIN.C`, **Ctrl+S** saves the selected source, **Ctrl+R** launches the matching prebuilt program (`MAIN.KX` for C++ or `MAINC.KX` for C) as a separate Ring 3 process, and **Ctrl+Q** or **Escape** exits. The default FAT32 image includes example executables for both languages. To compile your own edited source, run `scripts/kixcc.sh source.cpp MAIN.KX` or `scripts/kixcc.sh source.c MAINC.KX` in the Linux build environment, then copy the resulting `.KX` file to the FAT32 root. KIX OS currently supplies the C/C++ program ABI and runtime helpers, but it does **not** yet contain an on-device C/C++ compiler. The freestanding runtime includes allocation, output, sleep, integer formatting and a small `kix::Vector<T>`; exceptions, RTTI, static global constructors, iostreams and the full STL are not available.

## DOSBox Lite and Sound Player

The `dosbox` command opens a Ring 3 8086 real-mode compatibility runner. It accepts `.COM` programs and small MZ `.EXE` files, relocates MZ images into bounded conventional memory, and models 20-bit segmented addressing, the PSP, segment overrides, far calls/returns and common string instructions. The initial BIOS surface includes INT 10h teletype, mode set/query, and pixel read/write for VGA Mode 13h (320×200 indexed colour); DOS services include INT 21h functions 02h, 09h, 30h, 40h (stdout/stderr write) and 4Ch. Unsupported instructions, malformed EXE headers, out-of-range relocations and runaway execution stop safely.

This remains a KIX OS compatibility subset, **not the upstream DOSBox project**. The current MZ loader is intentionally size-bounded, and BIOS graphics support is an initial Mode 13h implementation rather than a complete VGA card or PC BIOS. Interactive DOS keyboard services, disk/file handles beyond the basic console output subset, sound-card emulation and the full DOS API are not implemented. `HELLO.COM`, `FEATURES.COM` and `DOSDEMO.EXE` are included as smoke-test examples.

The `sound` command opens a Ring 3 player using the shared KIX Audio effect bank. Press P for `SONG.KMS`, T for a test tone, 1–7 for coin, jump, laser, alarm, power-up, win and game-over effects, and S to stop. KIXGL DevGames uses the same effects through `SOUND 1..7` or `TONE frequency ticks`. `SONG.KMS` contains one frequency and duration per line, for example:

~~~text
440 8
494 8
523 12
0 4
~~~

A duration unit is one timer tick (about 10 ms). These effects use the bounded monophonic PC-speaker service. Separately, `wav` plays PCM RIFF/WAVE files through the kernel-owned AC97 DMA path when a compatible AC97 controller and codec are present; this is hardware-dependent and does not imply MP3 or other compressed-audio support.

## Keyboard layouts and text input

The active keyboard layout starts as English QWERTY on each boot. Use `keymap fr` for French AZERTY or `keymap en` to return to English; `keymap` displays the active layout and `keymap test` runs the built-in translation and accent-composition checks. The setting currently lasts for the running session and resets on reboot.

The French mapping includes the AZERTY letter positions, number-row symbols, `é`, `è`, `à`, `ç`, `ù`, AltGr symbols and common circumflex/diaeresis compositions such as `â`, `ê`, `î`, `ô`, `û`, `ä`, `ë`, `ï`, `ö` and `ü`. UTF-8 input is handled by the terminal command line, kernel Nano, Ring 3 Nano and C++ Studio. The small Ring 3 UI font approximates supported French accent marks; it is not a complete proportional Unicode font or a complete French keyboard standard.

## Mouse and launcher input

The `apps` launcher lists all 24 user-facing applications shipped in the FAT32 image, including Mesh Studio, 3D Lab, KIXGL tools, C++ Studio, KixBoy, DOSBox Lite and audio players. Items launch by mouse click or keyboard; Up/Down, Home/End, Page Up/Down, wheel scrolling, Enter and the original EN/FR digit shortcuts are supported. A failed launch is shown in the launcher instead of silently passing the key to the shell. Run `appstest` for the built-in shortcut mapping check.

PS/2 mouse initialization negotiates the standard three-byte protocol and attempts IntelliMouse wheel (ID 3) and Explorer five-button (ID 4) modes when the device supports them. USB support currently handles HID boot-protocol mice on UHCI/EHCI, keeps button state per device, combines movement from multiple connected mice, and accepts a fourth wheel byte when a device sends one. The wheel can scroll the Apps launcher, File Manager and HTML Viewer. Run `mouse stats` for device/report information and `mouse test` for parser/aggregation self-tests. Run `fattest` on a mounted writable FAT32 volume to exercise a file larger than one cluster, verify its contents, shrink it and delete it.

These improvements broaden common mouse compatibility but do not mean every vendor-specific mouse is supported. The new xHCI capability probe can identify USB 3.x controller/protocol information without changing controller ownership; it does not yet enumerate xHCI ports or transfer USB 3 data. Arbitrary HID report descriptors, wireless receiver special features and vendor-specific buttons remain outside the current implementation. A mouse can still fall back to standard three-byte PS/2 or three-byte USB boot reports when extended features are not negotiated or reported.

## Useful terminal commands

| Command | Purpose |
|---|---|
| help, about, version | System information |
| ls, cd, pwd, mkdir, touch, cat, rm, fattest | FAT32 files and directories; `fattest` checks multi-cluster read/write, overwrite and deletion |
| nano FILE | Edit a text file |
| apps | Browse and launch all 24 desktop applications with keyboard or mouse |
| taskmgr, calc, monitor, files | Open common desktop applications |
| paint, png FILE.PNG, asm FILE.ASM, wallpaper | Creative and desktop tools |
| dosbox, sound, wav | Expanded DOS .COM runner, PC speaker effects and AC97 PCM WAV player |
| devgames, kgl | Open KIXGL DevGames and run/edit KGL 3D game scenes |
| kixgl | Open the KIXGL texture, raycast and collision lab |
| cppstudio, cpp | Open the Ring 3 C/C++ Studio; Ctrl+R starts a compiled Ring 3 executable |
| mesh, cube3d, gltri, gameboy ROM.GB | 3D and Game Boy applications |
| games, basic FILE.BAS, html FILE.HTML | Games and experimental runtimes |
| run FILE.KX, spawn FILE.KX, runall, ps, kill PID | Ring 3 programs and process management |
| mem, uptime, service list, drivers, pci, usb list, mouse stats, fonttest | System, input and Unicode diagnostics |
| `keymap`, `keymap en`, `keymap fr`, `keymap test` | Show/switch English and French keyboard layouts and run mapping tests |
| `appstest` | Test Apps launcher Enter, number row, keypad and EN/FR shortcuts |
| `mouse stats`, `mouse test` | Show PS/2/USB mouse IDs, reports and buttons; test PS/2/USB mouse packet handling |
| proctest, restest, pmmtest, heaptest, drivertest, vmtest | Kernel, heap and isolation tests |
| user NAME, passwd, lock, auth status | Local account settings |
| windows, close, reboot, halt | Window and power controls |

## Build

The `VERSION` file is the single version source: `scripts/build.sh` validates it, injects `KIX_VERSION` into kernel compilation and renders the same value into both ISO and USB GRUB menus. The GitHub Actions workflow builds a 32-bit BIOS ISO and a bootable FAT32 USB image, then runs QEMU smoke tests for boot, FAT32 multi-cluster I/O and integrity, USB storage surprise-removal/reconnection and remount, UHCI/EHCI topology, xHCI capability discovery, USB HID hot-plug, English/French keyboard layout translation, PS/2 and USB mouse handling, Ring 3 C and C++ process launch, process isolation and fault recovery, DOSBox Lite 8086 execution, Ring 3 Nano/Task Manager/System Monitor, AC97 PCM WAV playback, Unicode rendering, PC-speaker effects, KIXGL DevGames, Paint, Mesh Studio, PNG/HTML viewers, games and process/resource lifecycle checks. The wallpaper settings application is included in the image, but its interactive keyboard path is temporarily excluded from automated QEMU coverage because injected keys are not being delivered reliably to that Ring 3 window; this does not affect compilation or the other smoke tests.

On Ubuntu 24.04, install the build tools:

~~~sh
sudo apt-get update
sudo apt-get install -y build-essential grub-pc-bin grub-common xorriso \
  dosfstools mtools parted qemu-system-x86 ccache
sudo env BUILD_JOBS=2 scripts/build.sh
~~~

The build script produces build/kix-os.iso, build/kix-os-usb.img, the KX32 programs and `KIXUNI.KXF`. It fetches the official GNU Unifont 18.0.02 Plane 0 HEX source and converts it into KIX glyph-map format. BUILD_JOBS accepts values from 1 to 4.

## Hardware target and limitations

- 32-bit Intel-compatible x86 CPU; Pentium 4 is a target.
- Legacy BIOS, MBR and GRUB 2; UEFI boot is not currently provided.
- A practical target of 1–2 GiB RAM; no dedicated GPU is required.
- FAT32 on supported ATA or USB mass-storage hardware.
- Real-hardware boot is reported by the maintainer; hardware coverage is still limited and must be validated model by model.
- USB HID boot keyboards/mice and mass storage are currently enumerated through UHCI/EHCI. xHCI is currently limited to PCI/MMIO capability discovery; USB 3 device enumeration and transfers, and arbitrary vendor-defined HID report descriptors, are not implemented.
- PS/2 mouse wheel/five-button support depends on the device accepting the IntelliMouse/Explorer sample-rate negotiation. Standard PS/2 three-byte packets remain the fallback.
- Graphics are CPU-rendered and intentionally bounded to keep the kernel and user API small.
- KIXGL supports triangle meshes, a depth buffer, directional/point lighting and nearest-sampled RGB24 textures (128×128 maximum per texture). Ray/AABB queries and basic AABB collision resolution are available to Ring 3 code. The renderer remains CPU software rendering: programmable shaders, hardware acceleration, Vulkan and complete OpenGL compatibility are not provided.
- KixBoy targets classic Game Boy .GB ROMs and ROM-only/MBC1 cartridges; Game Boy Advance .GBA, Game Boy Color and other mappers are not supported.
- HTML Viewer is experimental and does not execute JavaScript.
- Unicode rendering currently covers Plane 0; supplementary planes, Arabic shaping, bidirectional layout, combining-mark composition and general-purpose Unicode keyboard entry are not implemented. Keyboard input currently provides the EN/FR layouts and their supported Latin accented characters. Unifont itself provides code-point glyphs rather than complex-script shaping.
- DOSBox Lite is an 8086 `.COM` and bounded MZ `.EXE` compatibility subset, not a complete DOSBox emulator. It supports 20-bit real-mode addressing, selected DOS/BIOS interrupts, an initial VGA Mode 13h framebuffer and an instruction limit; it does not provide complete PC BIOS, DOS or VGA compatibility.
- Networking is disabled in the current offline-first build.

## Project direction

KIX OS is designed for older and low-resource computers: small core, fast startup, terminal-first workflow, open internals and extensible tools. User applications should move into Ring 3 with explicit, bounded system services; privileged hardware and core services stay in Ring 0. New features should preserve the offline-first and lightweight goals.

**Made by khalilxmodz™**

<!-- CI rebuild trigger: KIXGL DevGames + KGL + shared audio + DOS compatibility. -->

