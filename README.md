# KIX OS

**KIX OS** is a custom, open and extensible 32-bit x86 operating system written primarily in C++, with a small amount of Assembly for CPU entry and interrupt handling.

## Desktop apps and Mesh Studio improvements

The desktop application launcher now uses purpose-drawn pictogram icons rather than text initials. Paint Studio includes a spray brush. The File Manager supports copying and cutting regular files into a bounded 64 KiB clipboard, then pasting them under a new FAT 8.3 filename; cut removes the original only after the destination write succeeds.

### Mesh Studio

The Ring 3 Mesh Studio editor supports cube, pyramid, octahedron and cylinder primitives. Left-drag a selected vertex to move it along the active X/Y/Z axis; right-drag to orbit the model. Press C to toggle vertex painting, use [ and ] to choose a palette color, G/H to toggle the grid and axes, W to toggle wireframe, Space to toggle auto-rotation, and P to enter the free-camera preview. Keyboard controls remain available, and S exports the current mesh as MODEL.KXM.

The Ring 3 GUI ABI now exposes a bounded mouse-polling call. It returns surface-relative coordinates only for the process that owns the focused application window, and validates user pointers before returning mouse state.

## KIX OS 0.24-dev — GUI games, KIX BASIC and KixBoy

### Graphical games

The `games` terminal command opens a native framebuffer game launcher. Both games are rendered in their own KIX OS windows; they do not use the text console.

- **Pac-Man:** use the arrow keys to move, `P` or Enter to pause, and `R` to restart. Collect dots and power pellets while avoiding the ghosts.
- **Tetris:** Left/Right moves a piece, Up rotates it, Down drops it one row, Space performs a hard drop, `P` pauses, and `R` restarts.

### KIX BASIC

Run a numbered BASIC source file from the mounted FAT32 volume:

```text
basic GUESS.BAS
```

The build places the sample `GUESS.BAS` game in the FAT32 root directory. The current lightweight interpreter supports numeric variables (`A`–`Z`), arithmetic, string-literal and numeric `PRINT`, numeric `INPUT`, `LET`, `IF ... THEN`, `GOTO`, `GOSUB`, `RETURN`, `FOR ... TO ... STEP`, `NEXT`, `REM`, `CLS`, and `END`. Programs use line numbers, are limited to 128 lines and 16 KiB of source, and have an instruction budget to stop runaway loops. This is a practical BASIC subset, not a complete implementation of every historical BASIC dialect; variables and INPUT are numeric-only.

### Window controls

Every application window has title-bar controls to minimize, maximize, restore, and close it. Minimized windows can be restored from their taskbar tabs. Existing drag and resize behavior remains available.

### Paint Studio additions

Paint Studio includes the existing brush, eraser, line, rectangle, ellipse, filled shapes, color picker, fill bucket, palette, and undo/redo features. New keyboard shortcuts add a round brush (`Q`), horizontal mirror (`H`), vertical flip (`V`), and color inversion (`N`). `B` selects the regular brush, `E` the eraser, `L` the line, `R` the rectangle, `T` the filled rectangle, `O` the ellipse, `G` the filled ellipse, `I` the color picker, and `[` / `]` adjust brush size. Transforms can be undone.

### KixBoy ROM support

Use `gameboy` to launch the default `GAMEBOY.GB`, or choose another ROM from the FAT32 root directory:

```text
gameboy TETRIS.GB
```

KixBoy now loads a selected ROM and supports ROM-only cartridges and the MBC1 mapper (cartridge types 1–3), with up to 512 KiB of ROM and up to 32 KiB of cartridge RAM. ROM selection is stored in `GBROM.TXT`. MBC3/MBC5, Game Boy Color, real-time clocks, and persistent battery-backed save files are not implemented yet. If the selected ROM is larger than the current limit or uses an unsupported mapper, KixBoy reports the limitation instead of silently treating it as a supported game.

## Project vision — permanent long-term direction

KIX OS is intended to run on **weak and older computers**, remain **extremely fast and lightweight**, and stay open for deep modification and extension. The system should not impose artificial limits on what can be built for it: users should be able to change system components, add features, create tools, and extend the operating system while it is running where the architecture safely permits it.

The intended desktop is deliberately minimal:

- A beautiful, simple **blue background**.
- A **terminal-first interface** where nearly all configuration, development, system management and daily work happen through the terminal.
- Only a small number of graphical components where they genuinely improve usability.
- Low idle resource use; optional features should not become mandatory background services.

The long-term platform may grow to include graphics and application technologies such as **OpenGL, Vulkan, and Java/JVM**, provided the required hardware drivers and runtime layers can be implemented without sacrificing the lightweight core. These are future optional capabilities, not current features or minimum dependencies.

This vision is a permanent design constraint for future KIX OS work: **lightweight first, fast first, open and extensible by design**. Do not turn KIX OS into a heavy desktop environment just to add a GUI.

## Permanent application architecture decision — kernel-resident applications

**This is a permanent KIX OS design decision:** all built-in KIX OS applications will run inside the kernel in **Ring 0**. They are kernel-resident components, not separate user-space processes, and this project will not migrate these built-in applications to Ring 3 as a future architecture goal.

This policy applies to the built-in graphical and system applications, including:

- Task Manager
- Calculator
- System Monitor
- File Manager
- Nano Editor

The applications will continue to use the kernel's own window manager, framebuffer renderer, input handling, filesystem and kernel services. Their windows may be opened, moved, focused and closed independently through terminal commands, while the application code itself remains part of the kernel.

This choice is intentional and is not a temporary development shortcut. KIX OS prioritizes a compact, directly integrated, terminal-first system with full kernel-level control. Future development should improve the safety and reliability of kernel-resident applications through strict internal APIs, resource ownership, bounds checking, lifecycle management and failure handling **without changing this Ring 0 decision**.

**Accepted trade-off:** a fault in a kernel-resident application can affect or crash the whole operating system, and these applications do not receive Ring 3 process isolation from one another. This risk is accepted as part of the chosen architecture and should be reduced through careful kernel engineering, not by moving the built-in applications to user space.

This policy concerns the built-in KIX OS applications. It does not prohibit the operating system from supporting other kinds of user programs or processes where separately required; it specifically fixes the execution model of the built-in applications listed above.

## Target hardware and boot

- Intel Pentium 4 and compatible 32-bit x86 CPUs
- Legacy BIOS, MBR and GRUB 2 Multiboot 1
- A practical target of 1–2 GiB installed RAM; the current direct-mapped allocator uses the first 1 GiB
- VGA text console and polled PS/2 keyboard
- FAT32 storage via supported USB or ATA devices
- No dedicated graphics card required


## Current development direction — offline-first KIX OS

The current build intentionally disables the Internet/network stack. Ethernet, IPv4, DHCP, DNS, TCP and UDP are not initialized, exposed as terminal commands, or included in the kernel image. The network driver sources are retained in the repository for possible future work, but they are dormant and are not part of the current system. KIX OS currently focuses on local hardware, USB HID, storage, process isolation and a lightweight offline terminal.

The framebuffer terminal can be dragged by holding the left button on its title bar with a supported USB boot-protocol HID mouse. Mouse input is polled alongside keyboard input; no background GUI service or extra scheduler task is required. The UI remains software-rendered and keeps the VGA fallback.

## KIX OS 0.7-dev

- Freestanding 32-bit C++ kernel with Multiboot entry assembly
- Own GDT with kernel/user segments and a 32-bit TSS
- IDT exception, timer and system-call gates
- 100 Hz PIT timer and round-robin process scheduling
- Hardware paging enabled with supervisor-only 4 MiB identity mappings for the first GiB
- Separate process page directories with user-accessible code, heap, API and stack mappings
- Ring 3 program entry and int 0x80 system calls
- User API trampolines for putc, puts, alloc and free
- Process table with up to 16 slots, ready/running/exited states, spawn, kill and reap
- Service registry with start/stop callbacks and a built-in uptime service
- Physical page allocator and kernel heap
- USB 1.1 UHCI and USB 2.0 EHCI mass-storage BOT, hub enumeration, ATA PIO LBA28, FAT32 and Nano-style editor
- KX32 C/C++ sample programs built by the host-side kixcc.sh helper
- GitHub Actions build, QEMU boot and user-program smoke tests

## KIX OS 0.8-dev — Kernel hardening and memory

- User address spaces allocate page tables on demand across the 1–2 GiB user virtual region instead of being limited to three fixed tables.
- User code and the API page are mapped read-only; process heap and stack pages remain writable. The kernel keeps CR0.WP enabled.
- Mapping and unmapping update the TLB when the affected address space is active.
- Range validation and bounded copy helpers move data between Ring 3 and the kernel without directly dereferencing untrusted user pointers.
- The puts system call validates user memory and has a strict 2 KiB limit.
- The physical allocator uses next-fit contiguous-run search to reduce repeated scans from the beginning of RAM.
- Legacy x86 exception gates are installed for vectors 0–31, with error code, EIP and page-fault address diagnostics.
- Freeing a process heap allocation releases its physical pages; the allocator can reuse freed virtual ranges.

## KIX OS 0.9-dev — Drivers and networking

- PCI configuration-mechanism-1 enumeration and device lookup.
- A small driver registry with startup state and a drivers shell command.
- RTL8139 PCI 10/100 Ethernet driver using bus-master DMA, a 32 KiB receive ring, four transmit buffers and polling I/O.
- Intel PRO/1000 82540EM-compatible e1000 driver using DMA descriptor rings and polling I/O; both NIC backends share a generic Ethernet interface.
- Ethernet frame handling, ARP request/reply and a small ARP cache.
- IPv4 configuration stored in RAM, IPv4 header validation and ICMP echo request/reply support.
- Commands: net info, net drivers, net poll, net config IP MASK GATEWAY and net ping IP.
- QEMU CI attaches both emulated RTL8139 and Intel e1000 adapters and verifies network startup and transport traffic on each backend.

The IPv4 address, mask, gateway and DNS server can be obtained from DHCP or configured manually; static settings are not persistent across reboot. Networking is an initial wired-Ethernet implementation, not a complete Internet stack.

## KIX OS 0.10-dev — Process contexts, transport networking and drivers

- Process states now include READY, RUNNING, BLOCKED and EXITED.
- A process can block for a number of PIT ticks through the Ring 3 API; the timer wakes it and the scheduler resumes its saved interrupt context.
- The program API adds cooperative yield and sleep calls. The C++ sample exercises both paths in QEMU.
- The scheduler keeps the shell suspended while all scheduled processes are temporarily sleeping, then resumes them when the timer wakes them.
- The common driver manager now starts storage and network backends. ATA PIO and UHCI USB storage are discovered through the same startup path and block initialization is idempotent.
- PCI enumeration records six BAR resources and interrupt routing information, supports class-based matching, and exposes a pci inventory command.
- The UHCI driver uses the shared PCI inventory to locate class 0C/03/00 controllers.
- The RTL8139 driver recognizes several compatible PCI vendor/device IDs.
- UDP adds checksum validation, datagram transmission and a one-packet receive buffer.
- TCP adds a minimal outbound client with SYN/SYN-ACK establishment, ACK tracking, payload send/receive and connection close states.
- DHCP performs DISCOVER, OFFER, REQUEST and ACK negotiation and applies the leased IPv4 address, subnet mask, gateway and DNS server in RAM.
- QEMU CI tests Ring 3 sleep/yield, DHCP leasing, UDP transmission, TCP connection establishment and PCI inventory.

**Transport limitations:** TCP is an early outbound client, not a complete general-purpose TCP implementation. It does not yet provide listening sockets, retransmission queues, congestion control, full flow control, or a socket API for Ring 3 programs. UDP receive buffering is intentionally small. DHCP lease renewal/rebinding and persistent configuration are not implemented. Networking currently supports wired RTL8139-family adapters and the Intel PRO/1000 82540EM-compatible e1000 family; other network controllers are not yet supported.

## KIX OS 0.11-dev — Expanded network drivers and MMIO

- A generic Ethernet interface separates the IPv4/transport stack from individual NIC drivers.
- RTL8139 remains supported and is selected first when present.
- Intel PRO/1000 82540EM-compatible Ethernet is supported through PCI BAR0 memory-mapped registers, DMA descriptor rings and polling.
- The kernel maps PCI MMIO windows into a supervisor-only, uncached 4 MiB virtual window beginning at 0xC0000000. This mapping is shared with process address spaces but is not user-accessible.
- The e1000 backend supports 32-bit MMIO BARs and 32-bit DMA addresses; 64-bit BAR mapping and 64-bit DMA are not implemented.
- QEMU CI boots and tests both RTL8139 and e1000 configurations separately, including DHCP lease acquisition, UDP transmission and TCP connection establishment, in addition to Ring 3 process tests.

The e1000 implementation has been validated with QEMU's emulated 82540EM (8086:100E). Real physical adapters have not yet been tested, and other e1000-family IDs should be treated as unverified until tested on hardware.

## KIX OS 0.12-dev — USB 2.0, EHCI and hub enumeration

- Adds a PCI EHCI USB 2.0 host-controller driver alongside the existing UHCI 1.1 driver.
- EHCI supports 32-bit BAR0 MMIO, BIOS/OS legacy ownership handoff, controller reset, the asynchronous schedule, queue heads and queue transfer descriptors.
- Implements USB control and bulk transfers with endpoint data-toggle tracking and transaction-translator routing fields for full-/low-speed devices behind a high-speed hub.
- Enumerates high-speed EHCI root-port devices and yields full-/low-speed root-port devices to the EHCI companion controller through PORT_OWNER.
- Enumerates USB hubs recursively, reads hub and port descriptors/status, powers ports when required, resets enabled downstream ports, assigns unique USB addresses and tracks child speed. Hub enumeration is bounded to four levels.
- UHCI now enumerates downstream hubs and devices too, including low-speed device transactions and preservation of the selected storage device's address, endpoints and data toggles.
- Adds EHCI USB Mass Storage Bulk-Only Transport (BOT) with SCSI READ CAPACITY(10), READ(10) and WRITE(10). EHCI is preferred by the block layer; UHCI and then ATA PIO remain fallback options.
- QEMU CI covers direct EHCI USB 2.0 mass storage, UHCI mass storage behind nested hubs, ICH9 EHCI-to-UHCI companion handoff with a USB 1.1 hub, FAT32 file creation/list/read-back/removal and the existing Ring 3 and network regressions.

**USB validation boundary:** QEMU verifies direct EHCI storage, nested UHCI hub storage, and full-/low-speed handoff from ICH9 EHCI to its UHCI companions. The EHCI transaction-translator code for full-/low-speed children behind a high-speed hub is implemented but is not yet covered by a QEMU high-speed-hub model test. No physical USB controller or device has been validated on real hardware yet. The current drivers are boot-time enumerators, not a full hot-plug/plug-and-play stack.

## KIX OS 0.13-dev — Terminal GUI, memory safety and kernel modules

- The Multiboot 1 header requests an 800x600x32 VBE framebuffer. When GRUB provides a compatible 16-bit RGB565, 24-bit RGB or 32-bit RGB framebuffer, KIX draws a blue gradient background, a centered translucent terminal panel and a visible caret using a compact 8x8 bitmap font.
- VGA text mode remains the fallback for machines or bootloaders that do not provide the requested framebuffer. The graphical layer is software-rendered and does not require a dedicated GPU or a windowing server.
- The terminal is still the primary shell and remains central to the display; this is not a general-purpose multi-window desktop.
- The physical memory manager no longer invents a fallback RAM range when the bootloader provides no usable memory information. Boot stops safely if available physical memory is below the minimum needed to continue.
- Adds an ELF32 ET_REL kernel module loader for 32-bit x86 modules. The loader validates headers and section bounds, loads allocatable sections, applies R_386_32, R_386_PC32 and R_386_PLT32 relocations, resolves a small explicit kernel API, and invokes kix_module_init / kix_module_exit.
- Modules execute in kernel Ring 0. The current manager supports up to 8 loaded modules, module files up to 512 KiB and a loaded image up to 1 MiB. It is an early trusted-module mechanism, not a security boundary.
- The exported module API currently provides terminal output, kernel heap allocation/free and uptime ticks. The kmod list, kmod load FILE and kmod unload NAME commands manage modules.
- scripts/kixmodcc.sh builds a freestanding ELF32 relocatable module. The build creates HELLO.KO, copies it to the FAT32 image, and QEMU smoke tests load, list and unload it.
- The QEMU workflow tests ten concurrently ready Ring 3 processes, module load/unload, FAT32 writes, DHCP, DNS A-record lookup, UDP/TCP and UHCI/EHCI storage. The primary UHCI scenario also attaches a USB keyboard and mouse behind a hub and tests keyboard removal/reconnection.

**Kernel module warning:** a Ring 0 module has full kernel privileges. A buggy or untrusted module can corrupt memory, hang the machine or overwrite storage. Only load modules that you built or inspected and trust.

**Current GUI boundary:** this is a small framebuffer terminal shell, not a complete graphics stack. No mouse-driven window manager, compositing API, OpenGL/Vulkan driver or font shaping system is implemented yet. The VGA fallback remains available when VBE framebuffer information is not supplied.

## KIX OS 0.14-dev — Kernel hardening and unified device lifecycle

  * The physical memory manager exposes checked page-ownership queries for kernel subsystems.
  * Ring 3 page mapping accepts only page-aligned physical frames currently owned by the PMM, preventing accidental exposure of arbitrary kernel or reserved frames.
  * Empty user page tables are detached, TLB-synchronized when active, and returned to the physical allocator as soon as their last mapping is removed.
  * Address-space and page-table walks validate allocator ownership and the expected user PDE before dereferencing paging structures.
  * The `vmtest` command exercises read-only code-style mappings, writable data mappings, cross-page user copies, unmapped-range rejection, and page-table reclamation.
  * The common driver registry now has explicit probe/start/stop callbacks and lifecycle states: REGISTERED, PROBING, STARTING, ACTIVE, STOPPING, FAILED and NO DEVICE.
  * Driver start/retry/stop commands expose lifecycle control. Existing storage and Ethernet registrations remain source-compatible; stop is unavailable unless a driver supplies a safe stop callback.

## KIX OS 0.14-dev — Physical page ownership and process isolation

- Each Ring 3 process receives a nonzero physical-page owner token tied to its process-table slot. Code, API, user-stack and heap frames are allocated through the user-page allocator and tagged to that owner.
- A user PTE may reference only a currently allocated frame tagged to the owning address space. Kernel-owned allocations, page directories, page tables, reserved memory, MMIO windows and frames owned by another process are rejected.
- Generic `pmm_free_pages` refuses to release user-owned frames. User frames can be released only by the matching owner or by process teardown after its address space has been deactivated and destroyed.
- Address-space walks verify the directory, supervisor-owned page tables, user PDE/PTE flags and exact physical-frame owner before user copies or unmaps.
- Process teardown switches away from an active address space, destroys its page tables and directory, releases all remaining frames carrying its owner token (including partial-construction allocations), frees its kernel stack and clears the process slot.
- `vmtest` checks cross-owner mapping rejection, kernel/reserved/MMIO frame rejection, read/write permissions, cross-page copies, stale PTE rejection and page-table reclamation.
- `proctest` repeatedly creates and destroys batches of processes and verifies that the free-page count returns to its original value.
- QEMU runs a victim/probe pair: one process maps and writes a private heap page while another attempts to read the same virtual address. The expected user-mode page fault must terminate only the probe, allow the victim to resume and return control to the shell. A separate invalid-opcode test checks Ring 3 exception containment.

## KIX OS 0.15-dev — Generation-safe process identity and resource hardening

- Each process slot has a monotonically increasing 24-bit generation. The opaque 32-bit process handle combines the slot index and generation; a handle is accepted only while the exact slot generation is active. A slot is retired instead of wrapping its generation and reviving an old handle.
- PIDs remain monotonically increasing for the lifetime of a boot and are never recycled. If the PID counter is exhausted, process creation fails safely.
- The Ring 3 API exposes the caller's PID and process handle, process-access queries and a handle-based terminate request. The kernel derives the actor from the currently running process; a caller cannot nominate another process as itself.
- Access policy permits a process to query itself, and permits a parent to query or terminate a direct child that is not currently running. Unknown rights, stale handles, unrelated processes, ancestors and self-termination are rejected.
- Syscalls 8–11 provide get-PID, get-handle, access-check and handle-based termination. They use fixed scalar arguments; pointer-bearing calls continue to use bounded user-copy helpers.
- Physical frame ownership stores the full generation-bound 32-bit process handle, not a recyclable 8-bit owner number. The PMM has a generation registry per owner slot, so a recycled process slot cannot inherit frames tagged with the previous generation. Owner-list cleanup performs a complete preflight before releasing any frame. User heap release validates all frames before unmapping and freeing; duplicate or wrong-owner releases are rejected.
- The scheduler verifies the process generation, address-space identity, privilege selectors, user entry address and stack mapping before dispatching a saved Ring 3 context. Invalid queued contexts are marked dead rather than resumed.
- `proctest` runs 256 batches of eight process lifecycles (2,048 creations) and checks monotonic PIDs, generation handles, stale-reference rejection, parent/child access policy and restoration of the baseline free-page count.
- The QEMU syscall probe checks stale/forged handles, invalid rights, self-termination denial, invalid pointers, double-free attempts and repeated heap allocate/free cycles. QEMU repeats Ring 3 invalid-opcode faults to check recovery after each crash.

This is additional hardening for the current single-core hobby kernel, not a formal security proof. The process table remains fixed at 16 slots, physical-memory ownership remains page-granular, and the kernel still trusts Ring 0 code and drivers.

## KIX OS 0.16-dev — Reference-counted Resource Objects

- Added a fixed-capacity kernel Resource Manager with 128 object slots, generation-based 32-bit handles and per-object owner identity.
- Resource objects track type, owner process handle, payload, payload size, destructor and reference count. Stale handles, wrong-owner operations, invalid state transitions and reference counter overflow are rejected.
- Resource creation starts with one owner reference. Retain adds a reference; release drops one. The destructor runs exactly once after the final reference is released.
- Destructors execute after the object enters a non-accessible DESTROYING state. If a destructor fails, the manager restores the object and its reference count so cleanup can be retried.
- Process teardown can revoke every remaining object owned by that process, invalidating handles before its address space disappears.
- Ring 3 heap allocations are now registered as RESOURCE_TYPE_USER_HEAP objects. Their destructor validates every mapped frame, unmaps the pages, and asks the PMM to release the entire non-contiguous frame set transactionally.
- The PMM's batch-release path validates the complete owner chain, requested frame ownership and duplicate addresses before changing allocation metadata.
- restest covers creation failure injection, wrong-owner checks, retain/release sequencing, failed destructor rollback, reentrant access during DESTROYING, owner-wide revocation, stale-handle rejection, 512 create/retain/release cycles and timer-interrupt preemption between test batches.
- Resource-manager metadata operations save and restore the processor interrupt state around critical sections. This is IRQ-safe for the current single-core kernel; it is not an SMP spinlock or a claim of multi-core safety.

## KIX OS 0.17-dev — Unified process and driver resource lifecycles

- Process address spaces register an ADDRESS_SPACE Resource Object before the page directory is allocated; Kernel Stack Resource Objects are registered before their physical pages are reserved.
- Failed process construction can unwind empty, partially constructed, and fully constructed address spaces and stacks through the same destructors.
- Driver Resource Objects act as roots for their DMA and MMIO child objects. Each driver receives a child-resource owner token in a namespace disjoint from Process Handles (process slots 1–16 versus driver tokens 0x21–0x30), preventing process teardown from revoking device resources.
- A driver root refuses destruction while any child object remains. Driver shutdown stops hardware first, then revokes child objects in reverse creation order, so DMA memory is not released while a device may still be using it.
- RTL8139 and e1000 DMA rings/buffers are Resource Objects. e1000 and EHCI BAR mappings are Resource Objects with an MMIO unmap destructor.
- MMIO mappings can be unmapped, TLB-invalidated, and reclaimed from the shared mapping window.
- Resource fault injection supports failures after a chosen number of successful creates, retains, releases, or owner-wide release attempts. Process and driver tests cover allocation rollback, failed stack/page-directory/DMA release, failed owner cleanup, retry, and leak accounting.

Resource object slots remain fixed at 128 and are retired rather than wrapping their 24-bit generations. Driver-owned DMA/MMIO resources and process address spaces/stacks are tracked through Resource Objects. Drivers without a safe stop callback intentionally retain device-visible resources after partial startup failure rather than freeing memory while hardware may still use it. This provides explicit kernel lifetime management, not a security boundary for Ring 0 code or drivers.

## KIX OS 0.18-dev — Safe driver unload and in-place recovery

- The Driver Manager now exposes `driver recover NAME`: it retries a failed stop/owner cleanup first, then probes and starts a fresh instance. Transitional states remain protected against concurrent start/stop requests.
- Storage and Ethernet are registered with stop callbacks. The storage callback drains both UHCI and EHCI host-controller paths; the Ethernet callback drains RTL8139 and e1000 backends.
- UHCI clears the Run bit and waits for `HCHalted` before clearing the frame-list base and disabling PCI I/O/bus mastering. EHCI masks interrupts, disables asynchronous and periodic schedules, waits for the controller to halt with both schedules inactive, resets it, and releases its tracked BAR mapping.
- RTL8139 disables receive/transmit, verifies the engines are inactive, resets the chip, disables PCI I/O/bus mastering, and frees its tracked RX/TX DMA pages. e1000 disables both DMA engines, verifies their enable bits, resets the device, disables bus mastering, frees DMA pages, and unmaps BAR0.
- Resource handles are cleared only after their destructor succeeds. A failed PMM release or MMIO unmap therefore remains owned and can be retried; a timeout never causes device-visible memory to be freed optimistically.
- FAT32 must be unmounted with `umount` before its storage driver can stop. `driver start`/`driver recover` remounts it when possible; `mount` retries the operation. Filesystem initialization starts storage through the Driver Manager so resources are never allocated outside the registered driver owner.
- UHCI/EHCI schedules and transfer buffers are static kernel BSS objects, not individually PMM-allocated pages. Their memory remains reserved for the kernel lifetime; controllers are halted (EHCI is also reset) and the frame-list/schedule state is detached before reuse. Dynamic NIC DMA allocations and the EHCI MMIO BAR mapping are reclaimed.
- `drivertest` now exercises a failed stop followed by cleanup retry and successful restart, checking that resource/page counts remain unchanged until stop succeeds.

## KIX OS 0.20-dev — Built-in applications and lightweight windows

KIX OS keeps the terminal as its primary interface while providing a compact set of built-in graphical applications. The window layer is rendered directly into the existing framebuffer: it does not require a graphical server, a GPU driver, an Internet connection or a heavyweight desktop environment.

### Application launcher

Run `apps` to open the Applications window. Use **Up/Down** and **Enter**, or the number keys **1–7**, to launch an application. Direct terminal commands remain available, so the launcher is optional.

| Application | Command | Purpose |
|---|---|---|
| Task Manager | `taskmgr` | Inspect Ring 3 processes; use Up/Down to select, `K` to stop an eligible waiting process, and `R` to refresh |
| Calculator | `calc` | Integer calculator with operator precedence, parentheses, remainder and checked overflow |
| System Monitor | `monitor` | View uptime, process count, physical-page usage and kernel-heap usage |
| File Manager | `files` | Browse the mounted FAT32 volume, create files/folders, delete selected entries, and open supported files |
| Nano Editor | `nano [FILE]` | Edit text files; `Ctrl+S` saves and `Ctrl+Q` closes with an unsaved-change warning |
| Paint Studio | `paint` | Draw and edit simple bitmap artwork |
| PNG Viewer | `png [FILE.PNG]` | Open a PNG directly or choose one from the current folder |


## Ring 3 graphics ABI, 3D Lab and KixBoy prototype

### Safe user graphics windows

KX32 programs now receive three additional append-only KixProgramAPI calls:

- gui_open(title) creates a window owned by the calling process handle.
- gui_blit(window, rgb24, 160, 144) copies one 160 x 144 RGB24 surface from validated Ring 3 memory into a kernel-owned buffer, then asks the window manager to render it.
- gui_close(window) closes only the caller's own window.

The kernel does not map physical framebuffer memory into a user address space. The syscall checks the process handle and dimensions, validates and copies the complete user buffer through the current address space, and only then updates the window's private surface. A closed window causes the next present call to fail, allowing the demo process to exit. Existing KX32 API fields retain their offsets; the new function pointers are appended.

### 3D Lab

Run CUBE3D.KX. This Ring 3 sample renders a rotating, perspective-projected wireframe cube into its own RGB buffer and presents frames through the graphics ABI. It uses integer fixed-point transforms and does not access VGA, VBE, PCI or framebuffer memory directly.

### KixBoy / Game Boy CPU and PPU experiment

Run KIXBOY.KX. This is an early Ring 3 emulator prototype, not yet a complete Game Boy emulator. It executes a built-in LR35902 test ROM with a deliberately small opcode subset and renders the Game Boy 160 x 144 monochrome tile-map format (2 bits per pixel) through the user graphics API. It does not yet load external GB ROM files, emulate the full CPU instruction set, timers, interrupts, audio, sprites or cycle-accurate LCD timing. These are explicit next development stages.

### Security test

GUIPROBE.KX first presents a valid user buffer, then attempts to submit an unmapped user address, and finally closes its own window. The QEMU smoke test expects the valid buffer to succeed, the unmapped pointer to be rejected without dereferencing it, and owner-authorized close to succeed.

### Paint Studio

- 320 × 180 RGB drawing canvas.
- Brush, eraser, straight-line, rectangle and flood-fill tools (`F`).
- Eight selectable colors and adjustable brush size.
- One-step Undo with `U` or `Ctrl+Z`; clear with `C`.
- Import a decoded PNG from PNG Viewer with `E`; the image is fitted to the canvas and Undo restores the previous canvas.
- Save with `Ctrl+S` as a standard 24-bit `ART.BMP` file on the mounted FAT32 volume.
- Shape previews redraw only the affected canvas region.

### PNG Viewer

- Opens PNG files from the terminal or File Manager.
- Supports non-interlaced, 8-bit grayscale, grayscale-alpha, RGB, RGBA and indexed-palette images.
- Supports stored, fixed-Huffman and dynamic-Huffman DEFLATE blocks.
- Current limits: 512 × 512 pixels and 512 KiB per file.
- Interlaced and non-8-bit PNG images are not supported yet.
- Use `+` / `-` to zoom, `W` to apply the image as a session wallpaper, `E` to import it into Paint Studio, and `B` to return to the image list.

A small RGBA PNG test fixture is included at `assets/SMOKE.PNG`. The QEMU smoke test exercises the kernel PNG decoder, launches Paint Studio from `apps`, imports PNG into Paint Studio, and opens a bundled wallpaper image.

### Window and input behavior

- Drag a window by its title bar with a supported mouse; click a window to focus it and its `X` control to close it.
- Press `Esc` to return keyboard focus to the terminal without closing open windows.
- Use `windows` to list open windows and `close` to close the focused or topmost window.
- Nano supports automatic indentation after Enter and four-space indentation with Tab.
- File Manager shortcuts: `N` creates a file, `M` creates a folder, and `D` followed by `Y` confirms deletion of the selected file or empty folder. `Home` / `End` jump to the first / last entry, `R` refreshes, `Enter` opens, and `Backspace` moves to the parent folder.
- Window input redraws only the affected top-level window. Moving a window redraws the union of its old and new screen areas; clipped terminal rendering avoids updating cells outside the affected region.

**Architecture note:** these graphical applications are currently trusted built-in kernel components running in Ring 0. They use the kernel framebuffer, keyboard and FAT32 services; they are not yet independent Ring 3 application binaries. A buggy built-in application can therefore affect the kernel. A supported framebuffer is required for graphical windows; otherwise KIX falls back to its VGA terminal.

**Testing status:** the developer has run and tested the built-in applications. Automated QEMU smoke coverage also includes opening the PNG fixture and launching Paint Studio from the application launcher. This does not yet imply validation on a wide range of physical computers.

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
- kmod list / kmod load FILE / kmod unload NAME — manage trusted Ring 0 modules

Existing storage and editor commands include ls, cd, pwd, mkdir, touch, cat, rm and nano.

## Memory and process model

- Page size: 4 KiB.
- User page tables are allocated lazily for virtual addresses from 1 GiB to 2 GiB.
- The kernel uses supervisor-only identity mappings for physical addresses below 1 GiB, using x86 4 MiB pages (PSE).
- PCI MMIO regions are mapped through a shared supervisor-only 4 MiB window at 0xC0000000 with cache-disable/write-through page flags.
- Process virtual addresses from 1 GiB to 2 GiB are reserved for user mappings. Each process receives its own page directory and code, heap, API and stack page tables.
- Physical allocations are currently kept in the first 1 GiB so the kernel can access frames through its direct identity map.
- User pointers passed to syscalls are checked against the calling process's present user pages and owner-tagged backing frames. The syscall dispatcher also checks the privilege level and active address space.
- Physical user frames are owner-tagged; a frame allocated for one process cannot be mapped or released through another process's address space or the generic kernel-page release API.
- Ring 3 processes cannot access the supervisor-only kernel identity map.
- The process scheduler is PIT-driven and uses a simple round-robin policy.
- The service manager is a callback registry; the built-in uptime service counts timer ticks.

## Building native programs

The compiler helper runs on the build host, not inside KIX OS. It uses the host GCC/G++ toolchain to produce a freestanding 32-bit KX32 image:

    bash scripts/kixcc.sh programs/hello.c build/HELLO.KX
    bash scripts/kixcc.sh programs/hello_cpp.cpp build/HELLOCPP.KX
    bash scripts/kixmodcc.sh modules/hello.cpp build/HELLO.KO

Copy the generated .KX file to the root of a mounted KIX FAT32 volume, then use:

    run HELLO.KX

Programs keep the small KixProgramAPI interface (putc, puts, alloc and free, plus process identity and access queries). User heap allocations are tracked as reference-counted kernel Resource Objects, while the API is mapped into each process and its call stubs enter the kernel through the Ring 3 system-call gate.

## Important limitations

This is an actively developed hobby operating system, not a production-secure general-purpose OS. The Ring 3 boundary is an early isolation layer; it is not a formal security certification, and Ring 0 code remains fully trusted.

- Current paging uses 4 MiB PSE kernel mappings and 4 KiB user mappings; there is no PAE, NX, SMEP/SMAP, copy-on-write or demand paging.
- The physical allocator currently manages only the first 1 GiB to keep kernel frame access simple and fast.
- The KX32 loader supports a small flat executable format, not ELF dynamic linking, shared libraries or a hosted C/C++ runtime.
- The C/C++ compiler helper still runs on the build host. A self-hosted compiler is a future milestone.
- The process table currently has 16 fixed slots and each process image is limited to 4 MiB. A slot is permanently retired if its 24-bit process-handle generation would wrap; PIDs are monotonic and are not recycled during a boot. Per-process physical ownership is enforced for user-backed frames, but this remains an early single-core kernel design rather than a formally verified security boundary.
- User heap allocation is page-granular and limited to a 4 MiB virtual arena per process.
- Services are lifecycle callbacks, not yet independent daemon processes.
- USB supports UHCI 1.1 and EHCI 2.0 for boot-time mass-storage discovery and BOT. Control and bulk transfers support storage; boot-protocol HID keyboards and mice plus interrupt-IN polling and periodic hot-plug detection have been added but remain under validation. Generic HID report descriptors, isochronous transfers, UAS, OHCI, xHCI, USB network adapters and a complete plug-and-play event model are not implemented. EHCI supports 32-bit BAR0 MMIO and 32-bit DMA addresses only. The hub walkers are bounded to four levels and one mass-storage device is exposed through the block layer. QEMU direct-EHCI storage and UHCI hub storage are tested; physical hardware and high-speed-hub transaction-translator combinations still require validation.
- ATA is polling PIO with LBA28; DMA and LBA48 are not implemented.
- FAT32 uses 8.3 short names; VFAT long filenames, Unicode names and journaling are not implemented.
- Networking currently supports RTL8139-family and Intel PRO/1000 82540EM-compatible wired Ethernet, ARP, IPv4, ICMP, DHCP, UDP and an early outbound TCP client. The e1000 driver uses a 32-bit BAR0 mapping; 64-bit BARs and real-hardware validation are not yet supported. DNS A-record queries over UDP are implemented using the DNS address supplied by DHCP. IPv6, Wi-Fi and USB network adapters remain unsupported. The NIC is polled rather than interrupt-driven.
- PCI discovery is implemented, but there is not yet a complete plug-and-play driver model for every existing hardware driver.
- The current framebuffer terminal GUI is an early software-rendered interface. OpenGL, Vulkan and Java/JVM remain future optional projects and are not implemented in this development build.

## Network setup

Example static configuration for a typical QEMU user-mode network:

    net config 10.0.2.15 255.255.255.0 10.0.2.2
    net info
    net ping 10.0.2.2

Use values appropriate for the connected LAN when running on real hardware. Network configuration is not saved to disk.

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

The USB image is a 512 MiB MBR/FAT32 disk image with GRUB, the KX32 sample programs and the ELF32 Ring 0 HELLO.KO module in its root directory.

## Repository layout

- boot/ — Multiboot entry and GRUB configuration
- kernel/include/ — kernel interfaces
- kernel/src/ — kernel, paging, architecture, process and service managers
- drivers/ — RTL8139 and Intel e1000 network drivers, USB UHCI/EHCI and ATA
- filesystem/ — FAT32 implementation
- editor/ — Nano-style editor
- include/ — KX32 application interface
- programs/ — C and C++ user-program samples
- modules/ — native Ring 0 kernel-module samples
- scripts/ — build, compiler helper, packer and QEMU test
- .github/workflows/ — CI

## KIX OS 0.21-dev — Assembly Studio and customizable wallpapers

### Assembly Studio

- Run `asm` to open a new `UNTITLED.ASM`, or `asm FILE.ASM` to edit an existing source file. The File Manager also opens `.ASM` and `.S` files in Assembly Studio.
- Assembly Studio uses the built-in editor with basic syntax coloring for comments, directives, labels and instruction lines. Use the standard editor controls: arrows, Home/End, Page Up/Down, Tab, Ctrl+S to save and Ctrl+Q to close.
- The editor accepts GNU Assembler (GAS) source using Intel syntax. It is an editor inside KIX OS; assembling is performed by the host-side `scripts/kixasm.sh` helper because a native assembler is not yet shipped in the kernel.
- Example: `bash scripts/kixasm.sh programs/hello_asm.S build/HELLOASM.KX`. The resulting KX32 image can be copied to a FAT32 KIX volume and started with `run HELLOASM.KX`.
- The build produces `HELLOASM.KX` and places it on the FAT32 USB image. The QEMU smoke test runs this Ring 3 Assembly sample.

### Desktop backgrounds

- Run `wallpaper` or open **Wallpaper Settings** from `apps` to choose Classic Blue, Starfield, Sunset Mountains, Forest or Cyber Grid.
- Use Up/Down and Enter, or keys 1–9, to select a wallpaper choice. The first five are procedural themes; the remaining four open bundled PNG previews. Supported mouse users can click a row.
- Open a PNG in the PNG Viewer and press `W` to use it as the desktop background for the current session, or press `E` to import it into Paint Studio. The image is fitted proportionally to the canvas, and the prior canvas is available through Undo. The viewer copies the decoded image into a bounded kernel wallpaper buffer, so the background remains available after the viewer closes.
- The chosen background is active for the current session and resets to the default at reboot; persistent settings are deferred until FAT32 configuration writes receive further validation. A custom image background is stretched to fill the framebuffer. Four bundled 320 × 180 PNG wallpapers are installed at the FAT32 root using 8.3-compatible names: `NEBULA.PNG`, `DAWN.PNG`, `FOREST.PNG` and `CIRCUIT.PNG`. Select one in Wallpaper Settings to preview it, then press `W` in PNG Viewer to apply it.
- Built-in themes are rendered procedurally and require no extra image files or graphics driver. PNG wallpapers inherit the viewer's current format and image-size limits.

### Application launcher

The launcher now includes nine built-in tools: Task Manager, Calculator, System Monitor, File Manager, Nano Editor, Paint Studio, PNG Image Viewer, Assembly Studio and Wallpaper Settings. Use Up/Down to browse the list and Enter or 1–9 to launch an application.

**Security note:** Assembly Studio and the other built-in GUI tools remain trusted Ring 0 components where noted by the application architecture. The host-side assembler does not execute inside KIX OS. Never assemble or run untrusted Ring 0 modules as if they were ordinary user programs.



## KIX OS 0.22-dev — Interactive 3D Lab, Paint Studio and KixBoy

### 3D Lab

Run `run CUBE3D.KX` to start the interactive 3D Lab. It draws a rotating, perspective-projected solid cube in a Ring 3-owned RGB surface using a depth buffer, triangle rasterization, face shading and visible edge rendering. The application stays open and accepts arrow keys to adjust rotation, `+` / `-` to zoom, Space to pause or resume rotation, `R` to reset, and Escape to close.

**Graphics boundary:** this build uses a CPU software rasterizer. It is a real 3D projection and depth-tested rendering pipeline, but it is **not OpenGL** and does not create an OpenGL context or use GPU acceleration. KIX OS still lacks a supported GPU driver and OpenGL implementation. An actual OpenGL backend remains a separate graphics-driver and API milestone; software rendering keeps this experiment runnable in the current lightweight framebuffer system.

### Paint Studio

Paint Studio keeps its 320 × 180 RGB canvas, PNG import, BMP export, Undo/Redo and dirty-region redraw. The palette now has 16 colours in two rows. New filled rectangle and filled ellipse tools complement brush, eraser, line, outline rectangle, outline ellipse, flood fill and colour picker. Use `T` for filled rectangle, `G` for filled ellipse, `B` brush, `E` eraser, `L` line, `R` rectangle outline, `O` ellipse outline, `F` flood fill and `I` colour picker. Use `[` / `]` for brush size, number keys for the first palette colours, or click any palette swatch to select all 16 colours.

### Assembly Studio

Assembly Studio adds broader x86 instruction and register highlighting, common GAS directives, quoted string highlighting, and in-document find. Press `Ctrl+F`, type a search term, and press Enter to find the next match; Escape cancels the search. Search matches are highlighted in the editor. Automatic indentation, line numbers, horizontal scrolling, save protection and the existing host-side `scripts/kixasm.sh` workflow remain available. The editor is still not a native in-kernel assembler.

### KixBoy / Game Boy Lab

Run `run KIXBOY.KX` to open the interactive 160 × 144 Game Boy experiment. The program first tries to load `GAMEBOY.GB` from the mounted FAT32 root; the build now includes a reproducible 32 KiB ROM-only demo image to exercise the new file-read system call. Directional keys control the Game Boy D-pad; `Z` and `X` map to A/B, Backspace maps to Select, Enter maps to Start, and Escape closes the emulator.

The CPU now has the common 8-bit load, arithmetic, flag, branch, stack, call/return, high-memory, and CB-prefixed bit/shift instruction families, plus initial timer and interrupt handling. The PPU draws scrolling background/window tile maps and 8 × 8 / 8 × 16 sprites with palette mapping. Cartridge support is currently limited to ROM-only MBC0 images up to 32 KiB. This remains an early emulator: banked MBC cartridges, full CPU coverage, exact scanline timing, LCD STAT behavior, sound, link cable and complete interrupt timing are not implemented. Unsupported opcodes stop the ROM with a visible diagnostic instead of silently continuing.

### Ring 3 API additions

- `gui_poll_key(window)` retrieves a bounded queue of keyboard events from the caller-owned application window.
- `file_read(path, output, capacity, bytes_read)` reads a FAT32 file through a kernel-owned 128 KiB staging buffer. The syscall validates the path, output range and length pointer, copies only through the caller's address space, and never exposes kernel or framebuffer pointers.
- User application window Escape events are delivered to the application rather than immediately stealing focus, allowing interactive Ring 3 apps to close themselves safely.

QEMU smoke coverage now starts the 3D and Game Boy applications, verifies that each presents a frame, checks that the shell remains responsive while they run, sends Escape, and verifies that both application windows are released. It also verifies that KixBoy reads the packaged `GAMEBOY.GB` image through the Ring 3 file API.

Made by **khalilxmodz™**

## KIX OS 0.23-dev — desktop controls, accounts, HTML and KIXGL

- Application Launcher rows now show compact per-app icons. The desktop taskbar keeps an Apps launcher and a Terminal restore button visible even when the terminal panel is hidden.
- The terminal panel can be hidden with its title-bar close control and restored from the taskbar without stopping the shell or losing its in-memory command history.
- Application windows can be resized from the bottom-right corner. Window movement and resizing stay inside the desktop area above the taskbar.
- Local account commands: user NAME, passwd, lock, auth status and auth boot on/off. Password verifiers use salted PBKDF2-HMAC-SHA256; account settings are stored in the FAT32 root as KIXAUTH.CFG. This is local password checking, not disk encryption or a secure boot chain.
- HTML pages can be created with touch PAGE.HTML, edited with nano PAGE.HTML, and opened from File Manager or with html PAGE.HTML. FAT32's short-name layer maps .HTML to the on-disk .HTM extension. The lightweight renderer supports basic headings, paragraphs, lists, line breaks and common text entities; it does not execute JavaScript, CSS, remote content or scripts. The document limit is 4095 bytes.
- gltri launches a Ring 3 3D triangle/prism demo. include/kixgl.h exposes a small OpenGL-style immediate-mode subset (glBegin, glVertex3f, glColor3ub, glRotatef, glClear and glFlush) backed by a CPU rasterizer with perspective projection and a depth buffer. This is a learning-friendly software implementation, not the Khronos OpenGL API, a GPU driver or hardware acceleration. The existing cube3d demo remains available.


## Experimental applications and current features (December 2026)

### BASIC execution

Both `basic DEMO.BAS` and `run DEMO.BAS` start the numbered BASIC interpreter. `run FILE.KX` continues to launch a Ring 3 executable. The build image includes `DEMO.BAS`; the QEMU smoke test exercises arithmetic, FOR/NEXT, IF/THEN and printed output.

### HTML Viewer — experimental only

**The HTML Viewer is an experiment, not a web browser.** It reads a local FAT32 file (maximum 4095 bytes) and displays a limited static representation of headings, paragraphs, lists, line breaks, horizontal rules and a few text entities. It does not execute JavaScript, CSS, scripts, styles, images, forms, hyperlinks, DOM events or remote/network content. `HTMLEXP.HTML` is a test fixture, not a supported website format.

### Desktop backgrounds

The wallpaper picker now contains 12 procedural themes — Classic Blue, Starfield, Sunset Mountains, Forest, Cyber Grid, Deep Ocean, Aurora, Desert Dunes, Graphite, Matrix Green, Ember Glow and Arctic Ice — plus the four bundled KIX PNG wallpapers. Rendering is integer-based and CPU-only; no network downloads or extra graphics dependencies are required.


## KIX Mesh Studio — first 3D model editor

Run `mesh` or `run MODEL3D.KX` to launch the Ring 3 model editor. It provides cube, pyramid and octahedron primitives, a live 3D wireframe preview, rotation on all three axes, zoom, vertex selection and per-axis vertex movement. Press `S` to export a text `.KXM` mesh as `MODEL.KXM`. The renderer is a compact CPU software renderer at 160×144; this is an initial lightweight modeling tool, not a full Blender replacement, sculpting suite or GPU-accelerated editor. The kernel export call accepts only root-level `.KXM` filenames and payloads up to 8 KiB.


## Studio and emulator notes

- **Mesh Studio:** press `P` to run the model preview. Move the free camera with `W/A/S/D`, raise or lower it with `Q/E`, and look around with the arrow keys. Press `P` to return to editing; `Esc` closes the studio.
- **Paint Studio:** `Ctrl+S` exports `ART.PNG`. Press `A` to toggle a transparent canvas (shown with a checkerboard), and `M` to place text; click the canvas and type. Press `Tab` or click a palette color to finish text entry.
- **Display modes:** the bootloader requests 1280×720, with 1024×768 and 800×600 fallback modes when available. Actual resolution depends on firmware and display support.
- **KixBoy ROM selection:** run `gameboy` to open the File Manager picker, choose a `.GB` cartridge, then press Enter. The bundled `GAMEBOY.GB` is **KIX DASH**, an original playable homebrew made for this project (D-pad Left/Right moves the runner toward the goal). You can also launch a known filename with `gameboy NAME.GB`. The current core emulates classic monochrome Game Boy cartridges (ROM-only/MBC1, up to 512 KiB); it does **not** run Game Boy Advance `.GBA` ROMs. GBA requires a separate ARM7TDMI-based emulator.
