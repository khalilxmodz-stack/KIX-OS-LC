# KIX OS

**KIX OS** is a lightweight, open and extensible 32-bit x86 operating system written mainly in C++, with standalone C/C++ applications executing in Ring 3.

> **Development snapshot — 7 December 2026.** This is an experimental hobby OS. Build and QEMU smoke tests are automated; hardware compatibility and application coverage are still evolving.

## Current highlights

- Legacy BIOS / MBR boot using GRUB 2 and Multiboot 1.
- 32-bit protected-mode kernel, GDT/TSS, IDT exceptions, timer interrupts and int 0x80 system calls.
- Paging with separate user address spaces, read-only user code/API mappings, bounded user-pointer copies and process-owned memory.
- Process handles with generation checks, Resource Objects, owner-aware cleanup and failure-injection tests.
- FAT32 storage, ATA PIO, USB UHCI/EHCI mass-storage, USB HID keyboard/mouse and Nano-style editing.
- Blue, terminal-first desktop with draggable, resizable and minimizable windows.
- Ring 3 GUI surfaces with per-frame dimensions up to **320×240 RGB24**; the window manager scales the image to fit the application window while preserving aspect ratio.
- Ring 3 Mesh Studio, KIXGL 3D Lab, software triangle demo and KixBoy/Game Boy emulator.
- Paint Studio, PNG Viewer, Assembly Studio, KIX BASIC, HTML Viewer (experimental), Pac-Man and Tetris GUI applications.
- Local account name/password support and selectable desktop wallpapers.
- Offline-first runtime: networking sources are retained for research, but network initialization and Internet access are disabled in the current boot configuration.

## Mesh Studio and KIXGL

Mesh Studio is a standalone Ring 3 program (MODEL3D.KX), not a kernel-resident editor. It uses the shared KIXGL software renderer for filled triangle meshes, perspective projection, depth testing and lighting. Light calculations run inside KIXGL; Mesh Studio changes light parameters through the API rather than implementing its own shading pipeline.

### Editor controls

| Input | Action |
|---|---|
| 1–5 | Cube, pyramid, octahedron, cylinder or low-poly sphere |
| Arrow keys / Q / E | Orbit the model |
| Mouse right-drag | Orbit the model; in Preview, look around |
| Mouse left-drag | Move a selected vertex along the active axis |
| Tab | Select the next vertex |
| X / Y / Z, then A / D | Choose an axis and move the selected vertex |
| C, [ / ] | Toggle vertex painting and choose a palette color |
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
| S | Export MODEL.KXM |
| Esc | Exit Mesh Studio (or leave Preview first) |

KIXGL exposes a small OpenGL-style API for Ring 3 programs: triangle and convex polygon fan submission, depth testing, model rotation, camera positioning, zoom, directional lights, point lights, light intensity, radius and ambient contribution. Mesh Studio displays a live FPS counter and paces frames toward a 30 FPS ceiling to reduce unnecessary CPU work; actual FPS depends on the CPU and scene complexity. It is a software renderer, not hardware OpenGL; it does not claim Vulkan support.

## Ring 3 application migration

**The architecture target is to run every user-facing application as an isolated Ring 3 process.** Kernel mode remains responsible for privileged work such as drivers, memory management, filesystem operations, the scheduler, system calls and the window-server boundary.

The following graphical programs already run as Ring 3 KX32 applications:

- Mesh Studio (MODEL3D.KX)
- 3D Lab (CUBE3D.KX)
- KIXGL triangle demo (GLTRI.KX)
- KixBoy (KIXBOY.KX)
- Calculator (CALC.KX), File Manager (FILES.KX) and Paint Studio (PAINT.KX), using bounded Ring 3 filesystem and GUI system calls.

The legacy desktop launcher and remaining built-in windows — including Task Manager, System Monitor, Nano, PNG Viewer, Assembly Studio, wallpaper settings, HTML Viewer and GUI games — still contain kernel-side UI code. They have not all been migrated. Calculator, File Manager and Paint now have separate Ring 3 KX32 launch paths; their old built-in implementations remain as fallback until their removal is separately validated.

Third-party and experimental KX32 programs are loaded into their own address spaces. A program fault should terminate that process rather than execute the program in Ring 0. The kernel still owns the framebuffer and validates each GUI frame, keyboard event, mouse query and file operation at the syscall boundary.

## Useful terminal commands

| Command | Purpose |
|---|---|
| help, about, version | System information |
| ls, cd, pwd, mkdir, touch, cat, rm | FAT32 files and directories |
| nano FILE | Edit a text file |
| apps, taskmgr, calc, monitor, files | Open desktop applications |
| paint, png FILE.PNG, asm FILE.ASM, wallpaper | Creative and desktop tools |
| mesh, cube3d, gltri, gameboy ROM.GB | 3D and Game Boy applications |
| games, basic FILE.BAS, html FILE.HTML | Games and experimental runtimes |
| run FILE.KX, spawn FILE.KX, runall, ps, kill PID | Ring 3 programs and process management |
| mem, uptime, service list, drivers, pci, usb list | System diagnostics |
| proctest, restest, pmmtest, drivertest, vmtest | Kernel and isolation tests |
| user NAME, passwd, lock, auth status | Local account settings |
| windows, close, reboot, halt | Window and power controls |

## Build

The GitHub Actions workflow builds a 32-bit BIOS ISO and a bootable FAT32 USB image, then runs QEMU smoke tests for boot, USB/HID, Ring 3 isolation, GUI programs, Mesh Studio, KIXGL and storage.

On Ubuntu 24.04, install the build tools:

~~~sh
sudo apt-get update
sudo apt-get install -y build-essential grub-pc-bin grub-common xorriso \
  dosfstools mtools parted qemu-system-x86 ccache
sudo env BUILD_JOBS=2 scripts/build.sh
~~~

The build script produces build/kix-os.iso, build/kix-os-usb.img and the compiled KX32 sample programs. BUILD_JOBS accepts values from 1 to 4.

## Hardware target and limitations

- 32-bit Intel-compatible x86 CPU; Pentium 4 is a target.
- Legacy BIOS, MBR and GRUB 2; UEFI boot is not currently provided.
- A practical target of 1–2 GiB RAM; no dedicated GPU is required.
- FAT32 on supported ATA or USB mass-storage hardware.
- Graphics are CPU-rendered and intentionally bounded to keep the kernel and user API small.
- KIXGL currently supports triangles, a depth buffer and basic directional/point lighting; no textures, shader language, hardware acceleration, Vulkan or complete OpenGL compatibility.
- KixBoy targets classic Game Boy .GB ROMs and ROM-only/MBC1 cartridges; Game Boy Advance .GBA, Game Boy Color and other mappers are not supported.
- HTML Viewer is experimental and does not execute JavaScript.
- Networking is disabled in the current offline-first build.

## Project direction

KIX OS is designed for older and low-resource computers: small core, fast startup, terminal-first workflow, open internals and extensible tools. User applications should move into Ring 3 with explicit, bounded system services; privileged hardware and core services stay in Ring 0. New features should preserve the offline-first and lightweight goals.

**Made by khalilxmodz™**
