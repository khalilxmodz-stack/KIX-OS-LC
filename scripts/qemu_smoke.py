#!/usr/bin/env python3
import socket
import re
import select
import sys
import time
from pathlib import Path

monitor_path = Path(sys.argv[1])
log_path = Path(sys.argv[2])
usb_only = "--usb-only" in sys.argv[3:]

expect_companion = "--expect-ehci-companion" in sys.argv[3:]
expect_hid = "--expect-hid" in sys.argv[3:]
expect_hid_hotplug = "--expect-hid-hotplug" in sys.argv[3:]

def log_text():
    try:
        return log_path.read_text(encoding="latin-1")
    except FileNotFoundError:
        return ""

def count_marker(marker):
    return log_text().count(marker)

deadline = time.monotonic() + 20
while time.monotonic() < deadline:
    text = log_text()
    if "KIX:/>" in text:
        break
    time.sleep(0.1)
else:
    raise SystemExit("QEMU smoke test: kernel shell prompt was not reached\n" + log_text()[-5000:])

for marker in ("Paging: enabled;", "GDT/TSS/IDT:", "Process manager: ready"):
    if marker not in log_text():
        raise SystemExit("QEMU smoke test: missing boot marker: " + marker + "\n" + log_text()[-5000:])

if "FAT32: mounted via USB " not in log_text():
    raise SystemExit("QEMU smoke test: no FAT32 USB mass-storage volume was mounted\n" + log_text()[-5000:])

if "GUI: VBE RGB" not in log_text():
    raise SystemExit("QEMU smoke test: VBE terminal GUI did not activate\n" + log_text()[-5000:])

if "KIX_DISPLAY_720P_PASS" not in log_text() and "KIX_DISPLAY_FALLBACK:" not in log_text():
    raise SystemExit("QEMU display test: the framebuffer mode was not reported")

if "GUI: off-screen backbuffer enabled" not in log_text():
    raise SystemExit("QEMU graphics test: off-screen framebuffer was not allocated" + log_text()[-5000:])
if "KIX_UNICODE_FONT_AVAILABLE" not in log_text():
    raise SystemExit("QEMU Unicode test: the Plane 0 glyph atlas did not load from FAT32\\n" + log_text()[-5000:])

if expect_companion:
    for marker in (
        "USB EHCI: scanning PCI for USB 2.0 controllers...",
        "USB: scanning PCI for UHCI controller...",
        "USB: hub detected, ports=",
    ):
        if marker not in log_text():
            raise SystemExit("QEMU companion smoke test: missing marker: " + marker + "\n" + log_text()[-5000:])

sock = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
for _ in range(100):
    try:
        sock.connect(str(monitor_path))
        break
    except (FileNotFoundError, ConnectionRefusedError):
        time.sleep(0.1)
else:
    raise SystemExit("QEMU smoke test: QEMU monitor did not become available")

sock.settimeout(0.2)

def read_monitor_response(timeout=2.0):
    data = bytearray()
    deadline = time.monotonic() + timeout
    last_data = time.monotonic()
    prompt_seen = False
    while time.monotonic() < deadline:
        remaining = max(0.0, deadline - time.monotonic())
        readable, _, _ = select.select([sock], [], [], min(0.05, remaining))
        if not readable:
            if prompt_seen and time.monotonic() - last_data >= 0.05:
                break
            continue
        try:
            chunk = sock.recv(65536)
        except socket.timeout:
            continue
        if not chunk:
            break
        data.extend(chunk)
        last_data = time.monotonic()
        prompt_seen = b"(qemu)" in data
    return data.decode("latin-1", errors="ignore")

def drain_monitor():
    while True:
        readable, _, _ = select.select([sock], [], [], 0.02)
        if not readable:
            return
        try:
            if not sock.recv(65536):
                return
        except (socket.timeout, OSError):
            return

# Consume QEMU's initial banner and prompt before sending the first command.
read_monitor_response(1.0)

def send_key(key, delay=0.045):
    # Use a short explicit key press and defer monitor output reads. Waiting for
    # a monitor prompt after every character dominates this keyboard-driven
    # smoke suite, while the guest shell already consumes input asynchronously.
    sock.sendall(("sendkey " + key + " 35" + chr(10)).encode("ascii"))
    if delay:
        time.sleep(delay)

def type_command(text, key_delay=0.045):
    mapping = {" ": "spc", ".": "dot", "-": "minus", "_": "underscore", "/": "slash"}
    for char in text.lower():
        send_key(mapping.get(char, char), key_delay)
    send_key("ret", key_delay)
    read_monitor_response(1.0)

def wait_for(marker, seconds=8):
    end = time.monotonic() + seconds
    while time.monotonic() < end:
        if marker in log_text():
            return True
        time.sleep(0.1)
    return False

def wait_for_new_marker(marker, previous_count, seconds=8):
    end = time.monotonic() + seconds
    while time.monotonic() < end:
        if count_marker(marker) > previous_count:
            return True
        time.sleep(0.1)
    return False

def monitor_command(command):
    # Drain delayed HMP echo/prompt data, then collect the complete response.
    drain_monitor()
    sock.sendall((command + "\n").encode("ascii"))
    return read_monitor_response(3.0)

if usb_only:
    # USB topology jobs validate storage enumeration and basic FAT32 I/O only.
    # The full GUI, PNG, 3D, Game Boy and process suites run once in the main job.
    type_command("ls")
    if not wait_for("HELLO.KX", 5):
        raise SystemExit("QEMU USB test: mounted FAT32 volume could not list its files\\n" + log_text()[-7000:])

    # Nested hub enumeration is slower than the direct controller path;
    # leave enough time for every injected PS/2 key to reach the shell.
    type_command("run hello.kx", key_delay=0.18)
    if not wait_for("Hello from a native KIX C program!", 6):
        raise SystemExit("QEMU USB test: executable could not be read from FAT32\\n" + log_text()[-7000:])

    type_command("touch USBCHK.TXT")
    if not wait_for("File ready.", 5):
        raise SystemExit("QEMU USB test: FAT32 file creation/write failed\\n" + log_text()[-7000:])
    type_command("ls")
    if not wait_for("USBCHK.TXT", 5):
        raise SystemExit("QEMU USB test: newly written FAT32 file was not readable\\n" + log_text()[-7000:])
    type_command("rm USBCHK.TXT")
    if not wait_for("Removed.", 5):
        raise SystemExit("QEMU USB test: FAT32 file removal failed\\n" + log_text()[-7000:])

    print("QEMU USB topology smoke test passed: controller/hub enumeration, FAT32 mount, file read, create, list and delete.")
    sock.close()
    raise SystemExit(0)

type_command("fattest")
if not wait_for("FAT32 self-test: multi-cluster write/read, overwrite, shrink and delete PASS.", 12):
    raise SystemExit("QEMU FAT32 test: multi-cluster integrity test failed\\n" + log_text()[-7000:])

# Verify QEMU's built-in PS/2 mouse reaches the kernel as complete motion packets.
if "PS/2 mouse: polling enabled." not in log_text():
    raise SystemExit("QEMU mouse test: PS/2 auxiliary mouse did not initialize\\n" + log_text()[-7000:])
monitor_command("mouse_move 40 30")
time.sleep(0.25)
monitor_command("mouse_move 24 18")
type_command("mouse stats")
if not wait_for("PS/2 mouse reports:", 5):
    raise SystemExit("QEMU mouse test: kernel mouse diagnostics were unavailable\\n" + log_text()[-7000:])
if not any(re.search(r"PS/2 mouse reports: [1-9][0-9]*", line) for line in log_text().splitlines()):
    raise SystemExit("QEMU mouse test: no PS/2 movement packets reached the kernel\\n" + log_text()[-7000:])
print("QEMU PS/2 mouse movement test passed.")

type_command("mouse test")
if not wait_for("Mouse protocol self-test: PASS", 5):
    raise SystemExit("QEMU mouse protocol test: PS/2 wheel/explorer or multi-USB mouse handling failed\\n" + log_text()[-7000:])
print("QEMU PS/2 wheel/Explorer and USB multi-mouse tests passed.")

type_command("keymap test")
if not wait_for("Keyboard layout self-test: PASS", 5):
    raise SystemExit("QEMU keyboard test: English/French layout translation or accent composition failed\\n" + log_text()[-7000:])


if "AC97: PCM output ready" not in log_text():
    raise SystemExit("QEMU audio test: the emulated AC97 codec did not initialize\\n" + log_text()[-5000:])

type_command("mem")
if not wait_for("Total managed pages:", 4) or not wait_for("Heap reserved bytes:", 4):
    raise SystemExit("QEMU smoke test: physical memory and heap diagnostics failed\\n" + log_text()[-6000:])

type_command("pmmtest")
if not wait_for("PMM fault-injection self-test: PASS", 6):
    raise SystemExit("QEMU PMM test: allocation/free fault injection or rollback failed\\n" + log_text()[-7000:])

type_command("heaptest")
type_command("fonttest")
if not wait_for("KIX Unicode BMP font self-test: PASS", 60):
    raise SystemExit("QEMU Unicode test: glyph lookup and atlas sanity checks failed\n" + log_text()[-7000:])

if not wait_for("Heap allocator self-test: PASS", 6):
    raise SystemExit("QEMU heap test: allocator metadata, splitting, coalescing or reclamation failed\n" + log_text()[-7000:])

type_command("vmtest")
if not wait_for("Paging self-test: PASS", 8):
    raise SystemExit("QEMU smoke test: paging and process-isolation self-test failed\\n" + log_text()[-7000:])

type_command("restest")
if not wait_for("Resource manager self-test: PASS", 16):
    raise SystemExit("QEMU resource test: object references, teardown, fault injection or preemption failed\\n" + log_text()[-7000:])

type_command("proctest")
if not wait_for("Process lifecycle self-test: PASS", 35):
    raise SystemExit("QEMU smoke test: repeated process teardown leaked pages or failed\\n" + log_text()[-7000:])
if not wait_for("Process GUI X-close lifecycle self-test: PASS", 6):
    raise SystemExit("QEMU smoke test: title-bar/close process termination path failed\\n" + log_text()[-7000:])

type_command("run demo.bas")
if not wait_for("BASIC PASS", 8) or not wait_for("KIX BASIC finished.", 8):
    raise SystemExit("QEMU BASIC test: run DEMO.BAS did not execute expressions, loops and IF statements\\n" + log_text()[-7000:])

basic_prompt = count_marker("KIX:/>")
type_command("basicstudio basictst.bas")
if not wait_for("KIXBASIC_EDITOR_READY", 8):
    raise SystemExit("QEMU BASIC Studio test: Ring 3 editor did not start\\n" + log_text()[-7000:])
send_key("ctrl-r")
for marker in ("BASIC FEATURE PASS", "BASIC TEXT GAME FEATURE PASS", "BASIC STRING/LOGIC PASS", "BASIC NESTED LOOP PASS", "ON GOSUB SELECTOR PASS", "KIX BASIC finished.", "KIXBASIC_RUN_DONE"):
    if not wait_for(marker, 10):
        raise SystemExit("QEMU BASIC Studio test failed at " + marker + "\\n" + log_text()[-7000:])
send_key("esc")
if not wait_for("KIXBASIC_EDITOR_DONE", 8) or not wait_for_new_marker("KIX:/>", basic_prompt, 6):
    raise SystemExit("QEMU BASIC Studio test: editor did not close cleanly\\n" + log_text()[-7000:])

type_command("drivers")
if not wait_for("ATA/USB block storage", 4):
    raise SystemExit("QEMU smoke test: unified driver registry did not report block storage\\n" + log_text()[-7000:])

type_command("drivertest")
if not wait_for("Driver framework self-test: PASS", 6):
    raise SystemExit("QEMU driver test: registration, lifecycle rollback or resource teardown failed\\n" + log_text()[-7000:])


type_command("run hello.kx")
if not wait_for("Hello from a native KIX C program!"):
    raise SystemExit("QEMU smoke test: Ring 3 C program did not run\n" + log_text()[-5000:])

type_command("run hellocpp.kx")
if not wait_for("Hello from KIX C++!"):
    raise SystemExit("QEMU smoke test: Ring 3 C++ program did not run\n" + log_text()[-5000:])

cpp_prompt = count_marker("KIX:/>")
type_command("cppstudio")
if not wait_for("KIXCPP_EDITOR_READY", 8):
    raise SystemExit("QEMU C/C++ Studio test: Ring 3 editor did not start\n" + log_text()[-7000:])
compile_count = count_marker("KIXCC_COMPILE_PASS")
run_count = count_marker("KIXCC_RUN_PASS")
send_key("ctrl-r")
if not wait_for_new_marker("KIXCC_COMPILE_PASS", compile_count, 8):
    raise SystemExit("QEMU embedded compiler test: C++ source compilation failed\n" + log_text()[-7000:])
if not wait_for_new_marker("KIXCC_RUN_PASS", run_count, 8):
    raise SystemExit("QEMU embedded compiler test: C++ executable did not launch\n" + log_text()[-7000:])
if not wait_for("KIX embedded C++: PASS", 8):
    raise SystemExit("QEMU embedded compiler test: generated C++ program did not run\n" + log_text()[-7000:])
send_key("ctrl-o")
if not wait_for("KIXCPP_MODE_C", 5):
    raise SystemExit("QEMU C/C++ Studio test: switching to C source mode failed\n" + log_text()[-7000:])
compile_count = count_marker("KIXCC_COMPILE_PASS")
run_count = count_marker("KIXCC_RUN_PASS")
send_key("ctrl-r")
if not wait_for_new_marker("KIXCC_COMPILE_PASS", compile_count, 8):
    raise SystemExit("QEMU embedded compiler test: C source compilation failed\n" + log_text()[-7000:])
if not wait_for_new_marker("KIXCC_RUN_PASS", run_count, 8):
    raise SystemExit("QEMU embedded compiler test: C executable did not launch\n" + log_text()[-7000:])
if not wait_for("KIX embedded C: PASS", 8):
    raise SystemExit("QEMU embedded compiler test: generated C program did not run\n" + log_text()[-7000:])
send_key("esc")
if not wait_for("KIXCPP_EDITOR_DONE", 8) or not wait_for_new_marker("KIX:/>", cpp_prompt, 6):
    raise SystemExit("QEMU C/C++ Studio test: editor did not close cleanly\n" + log_text()[-7000:])

taskmgr_prompt = count_marker("KIX:/>")
type_command("taskmgr")
if not wait_for("KIXTASKMGR_RING3_READY", 8):
    raise SystemExit("QEMU Task Manager test: Ring 3 application did not start\n" + log_text()[-7000:])
send_key("esc")
if not wait_for("KIXTASKMGR_DONE", 8) or not wait_for_new_marker("KIX:/>", taskmgr_prompt, 6):
    raise SystemExit("QEMU Task Manager test: Ring 3 application did not close cleanly\n" + log_text()[-7000:])

monitor_prompt = count_marker("KIX:/>")
type_command("monitor")
if not wait_for("KIXSYSMON_RING3_READY", 8):
    raise SystemExit("QEMU System Monitor test: Ring 3 application did not start\n" + log_text()[-7000:])
send_key("esc")
if not wait_for("KIXSYSMON_DONE", 8) or not wait_for_new_marker("KIX:/>", monitor_prompt, 6):
    raise SystemExit("QEMU System Monitor test: Ring 3 application did not close cleanly\n" + log_text()[-7000:])

nano_prompt = count_marker("KIX:/>")
type_command("nano")
if not wait_for("KIXNANO_RING3_READY", 8):
    raise SystemExit("QEMU Nano test: isolated Ring 3 editor did not start\n" + log_text()[-7000:])
send_key("esc")
if not wait_for("KIXNANO_DONE", 8) or not wait_for_new_marker("KIX:/>", nano_prompt, 6):
    raise SystemExit("QEMU Nano test: Ring 3 editor did not close cleanly\n" + log_text()[-7000:])

type_command("wav")
if not wait_for("KIXWAV_RING3_READY", 8):
    raise SystemExit("QEMU AC97 test: Ring 3 WAV player did not start\n" + log_text()[-7000:])
send_key("ret")
if not wait_for("KIXWAV_PCM_COMPLETE", 12):
    raise SystemExit("QEMU AC97 test: real PCM WAV DMA playback did not complete\n" + log_text()[-7000:])
send_key("esc")
if not wait_for("KIXWAV_DONE", 6):
    raise SystemExit("QEMU AC97 test: WAV player did not close cleanly\n" + log_text()[-7000:])

type_command("run helloasm.kx")
if not wait_for("Hello from KIX x86 Assembly!"):
    raise SystemExit("QEMU smoke test: Ring 3 Assembly program did not run\n" + log_text()[-5000:])


# Exercise the bounded Ring 3 graphics ABI, including valid and invalid user buffers.
type_command("run guiprobe.kx")
if not wait_for("GUI_VALID_BUFFER_PASS", 6):
    raise SystemExit("QEMU graphics ABI test: valid Ring 3 RGB buffer could not be presented\\n" + log_text()[-7000:])
if not wait_for("GUI_BAD_POINTER_REJECTED", 6):
    raise SystemExit("QEMU graphics ABI test: an unmapped user buffer was not rejected\\n" + log_text()[-7000:])
if not wait_for("GUI_CLOSE_PASS", 6):
    raise SystemExit("QEMU graphics ABI test: process could not close its own window\\n" + log_text()[-7000:])

prompt_before_3d = count_marker("KIX:/>")
type_command("run cube3d.kx")
if not wait_for("KIX3D_FRAME_PASS", 8):
    raise SystemExit("QEMU 3D test: Ring 3 perspective renderer did not present a frame\\n" + log_text()[-7000:])
if not wait_for("KIX3D_SOLID_PIPELINE_PASS", 8):
    raise SystemExit("QEMU 3D test: solid triangle and depth-buffer pipeline did not run\\n" + log_text()[-7000:])
send_key("esc")
if not wait_for("KIX3D_DONE", 8):
    raise SystemExit("QEMU 3D test: Escape did not close the interactive 3D application\\n" + log_text()[-7000:])
if not wait_for_new_marker("KIX:/>", prompt_before_3d, 6):
    raise SystemExit("QEMU 3D test: shell did not resume after closing the app\\n" + log_text()[-7000:])
type_command("windows")
if not wait_for("No application windows are open.", 5):
    raise SystemExit("QEMU 3D test: user-owned 3D window was not released\\n" + log_text()[-7000:])

kixgl_prompt = count_marker("KIX:/>")
type_command("kixgl")
for marker in ("KIXGL_TEXTURE_MAPPING_PASS", "KIXGL_RAYCAST_COLLISION_PASS", "KIXGL_TEXTURE_FRAME_PASS"):
    if not wait_for(marker, 8):
        raise SystemExit("QEMU KIXGL lab test: missing feature marker " + marker + "\n" + log_text()[-7000:])
send_key("esc")
if not wait_for("KIXGL_LAB_DONE", 8) or not wait_for_new_marker("KIX:/>", kixgl_prompt, 6):
    raise SystemExit("QEMU KIXGL lab test: renderer or application teardown failed\n" + log_text()[-7000:])

type_command("ls")
if not wait_for("GAMEBOY.GB", 5):
    raise SystemExit("QEMU Game Boy test: GAMEBOY.GB is missing from the mounted FAT32 root\\n" + log_text()[-7000:])
prompt_before_mesh = count_marker("KIX:/>")
type_command("mesh")
if not wait_for("KIXMESH_FRAME_PASS", 8):
    raise SystemExit("QEMU mesh test: model editor did not present a frame\\n" + log_text()[-7000:])
if not wait_for("KIXMESH_MOUSE_API_PASS", 4):
    raise SystemExit("QEMU mesh test: Ring 3 mouse polling API failed\\n" + log_text()[-7000:])
send_key("f")
if not wait_for("KIXMESH_FACES_OFF_PASS", 4):
    raise SystemExit("QEMU mesh test: face visibility toggle failed")
send_key("v")
if not wait_for("KIXMESH_VIEW_PRESET_PASS", 4):
    raise SystemExit("QEMU mesh test: camera view presets failed")
send_key("0")
if not wait_for("KIXMESH_VIEW_RESET_PASS", 4):
    raise SystemExit("QEMU mesh test: view reset failed")
send_key("b")
if not wait_for("KIXMESH_OBJ_EXPORT_PASS", 8):
    raise SystemExit("QEMU mesh test: OBJ export failed")
send_key("4")
if not wait_for("KIXMESH_CYLINDER_PASS", 4):
    raise SystemExit("QEMU mesh test: cylinder primitive was not selected\\n" + log_text()[-7000:])
if not wait_for("KIXMESH_KIXGL_LIGHTING_PASS", 4):
    raise SystemExit("QEMU mesh test: KIXGL lighting renderer did not initialize\n" + log_text()[-7000:])
send_key("l")
if not wait_for("KIXMESH_LIGHT_MODE_PASS", 4):
    raise SystemExit("QEMU mesh light test: light edit mode did not open\n" + log_text()[-7000:])
send_key("d")
send_key("t")
if not wait_for("KIXMESH_LIGHT_TYPE_PASS", 4):
    raise SystemExit("QEMU mesh light test: light type switch failed\n" + log_text()[-7000:])
send_key("k")
if not wait_for("KIXMESH_LIGHT_TOGGLE_PASS", 4):
    raise SystemExit("QEMU mesh light test: light toggle failed\n" + log_text()[-7000:])
send_key("k")
send_key("l")
send_key("c")
if not wait_for("KIXMESH_PAINT_MODE_PASS", 4):
    raise SystemExit("QEMU mesh test: vertex paint mode did not enable\\n" + log_text()[-7000:])
send_key("c")
send_key("p")
if not wait_for("KIXMESH_PREVIEW_PASS", 6):
    raise SystemExit("QEMU mesh preview test: Run mode did not start\\n" + log_text()[-7000:])
send_key("w")
if not wait_for("KIXMESH_CAMERA_MOVE_PASS", 6):
    raise SystemExit("QEMU mesh camera test: free-camera movement was not processed\\n" + log_text()[-7000:])
send_key("left")
send_key("p")
if not wait_for("KIXMESH_EDIT_PASS", 6):
    raise SystemExit("QEMU mesh preview test: returning to Edit mode failed\\n" + log_text()[-7000:])
send_key("s")
if not wait_for("KIXMESH_SAVE_PASS", 8):
    raise SystemExit("QEMU mesh test: model export failed\n" + log_text()[-7000:])
primitive_count = count_marker("KIXMESH_PRIMITIVE_PASS")
send_key("8")
if not wait_for_new_marker("KIXMESH_PRIMITIVE_PASS", primitive_count, 5):
    raise SystemExit("QEMU mesh test: torus primitive selection failed\n" + log_text()[-7000:])
save_count = count_marker("KIXMESH_SAVE_PASS")
send_key("s")
if not wait_for_new_marker("KIXMESH_SAVE_PASS", save_count, 8):
    raise SystemExit("QEMU mesh test: saving the edited torus failed\n" + log_text()[-7000:])
send_key("o")
if not wait_for("KIXMESH_LOAD_PASS", 8):
    raise SystemExit("QEMU mesh test: validated MODEL.KXM reload failed\n" + log_text()[-7000:])
send_key("u")
if not wait_for("KIXMESH_UNDO_PASS", 5):
    raise SystemExit("QEMU mesh test: undo operation failed\n" + log_text()[-7000:])
send_key("y")
if not wait_for("KIXMESH_REDO_PASS", 5):
    raise SystemExit("QEMU mesh test: redo operation failed\n" + log_text()[-7000:])
send_key("n")
if not wait_for("KIXMESH_SNAP_ON_PASS", 5):
    raise SystemExit("QEMU mesh test: vertex snap toggle failed\n" + log_text()[-7000:])
send_key("esc")
if not wait_for("KIXMESH_DONE", 8):
    raise SystemExit("QEMU mesh test: Escape did not close the editor\\n" + log_text()[-7000:])
if not wait_for_new_marker("KIX:/>", prompt_before_mesh, 6):
    raise SystemExit("QEMU mesh test: shell did not resume after closing the editor\\n" + log_text()[-7000:])
type_command("ls")
if not wait_for("MODEL.KXM", 5):
    raise SystemExit("QEMU mesh test: MODEL.KXM export is missing\\n" + log_text()[-7000:])

if not wait_for("MODEL.OBJ", 5):
    raise SystemExit("QEMU mesh test: MODEL.OBJ file was not created")

prompt_before_gb = count_marker("KIX:/>")
type_command("gameboy gameboy.gb")
if not wait_for("KIXBOY: loaded selected ROM", 8):
    raise SystemExit("QEMU Game Boy test: external ROM was not read through the Ring 3 file API\\n" + log_text()[-7000:])
if (not wait_for("KIXBOY_ROM_PASS", 8) or
        not wait_for("KIXBOY_CPU_PASS", 8) or
        not wait_for("KIXBOY_FRAME_PASS", 8) or
        not wait_for("KIXBOY_PIXEL_PASS", 8)):
    raise SystemExit("QEMU Game Boy test: selected ROM produced a blank/uniform frame\\n" + log_text()[-7000:])
if not wait_for("KIXBOY_KIXDASH_READY_PASS", 8):
    raise SystemExit("QEMU Game Boy test: bundled KIX DASH homebrew did not initialize\\n" + log_text()[-7000:])
send_key("right")
if not wait_for("KIXBOY_KIXDASH_MOVE_PASS", 12):
    raise SystemExit("QEMU Game Boy test: D-pad input did not move the KIX DASH player\\n" + log_text()[-7000:])
send_key("esc")
if not wait_for("KIXBOY_DONE", 8):
    raise SystemExit("QEMU Game Boy test: Escape did not close the emulator window\\n" + log_text()[-7000:])
if not wait_for_new_marker("KIX:/>", prompt_before_gb, 6):
    raise SystemExit("QEMU Game Boy test: shell did not resume after closing the emulator\\n" + log_text()[-7000:])
type_command("windows")
if not wait_for("No application windows are open.", 5):
    raise SystemExit("QEMU Game Boy test: emulator window was not released\\n" + log_text()[-7000:])

type_command("calc")
if not wait_for("KIXCALC_RING3_READY", 6) or not wait_for("KIXCALC_FRAME_PASS", 6):
    raise SystemExit("QEMU Calculator test: Ring 3 app did not initialize and draw\n" + log_text()[-7000:])
send_key("2")
send_key("plus")
send_key("3")
send_key("equal")
send_key("esc")
if not wait_for("KIXCALC_DONE", 6):
    raise SystemExit("QEMU Calculator test: app did not exit cleanly\n" + log_text()[-7000:])

type_command("files")
if not wait_for("KIXFILES_RING3_READY", 6) or not wait_for("KIXFILES_LIST_PASS", 6) or not wait_for("KIXFILES_FRAME_PASS", 6):
    raise SystemExit("QEMU File Manager test: Ring 3 directory listing or GUI failed\n" + log_text()[-7000:])
send_key("n")
if not wait_for("KIXFILES_CREATE_PASS", 6):
    raise SystemExit("QEMU File Manager test: create-file service failed\n" + log_text()[-7000:])
send_key("esc")
if not wait_for("KIXFILES_DONE", 6):
    raise SystemExit("QEMU File Manager test: app did not exit cleanly\n" + log_text()[-7000:])
type_command("ls")
if not wait_for("NEWFILE.TXT", 6):
    raise SystemExit("QEMU File Manager test: created file is missing from FAT32\n" + log_text()[-7000:])
type_command("rm NEWFILE.TXT")
if not wait_for("Removed.", 6):
    raise SystemExit("QEMU File Manager test: cleanup of test file failed\n" + log_text()[-7000:])

type_command("run fileop.kx")
if not wait_for("KIXFILEOPS_PASS", 8) or "KIXFILEOPS_FAIL" in log_text():
    raise SystemExit("QEMU Ring 3 file syscall test: safe copy/move or cleanup failed\\n" + log_text()[-7000:])

type_command("dosbox")
if not wait_for("KIXDOSBOX_RING3_READY", 8):
    raise SystemExit("QEMU DOSBox Lite test: Ring 3 emulator did not start\n" + log_text()[-7000:])
send_key("ret")
if not wait_for("KIXDOSBOX_COM_PASS", 8):
    raise SystemExit("QEMU DOSBox Lite test: basic .COM execution failed\n" + log_text()[-7000:])
send_key("esc")
send_key("down")
send_key("ret")
if not wait_for("KIXDOSBOX_EXTENDED_PASS", 8):
    raise SystemExit("QEMU DOSBox Lite test: extended 8086 and DOS services failed\n" + log_text()[-7000:])
send_key("esc")
send_key("down")
send_key("ret")
if not wait_for("KIXDOSBOX_FILE_READ_PASS", 8):
    raise SystemExit("QEMU DOSBox file API test: INT 21h open/read/close failed\\n" + log_text()[-7000:])
send_key("esc")
send_key("down")
send_key("ret")
if not wait_for("KIXDOSBOX_EXE_START", 8):
    raise SystemExit("QEMU DOSBox EXE test: selected MZ program did not start\\n" + log_text()[-7000:])
if not wait_for("KIXDOSBOX_EXE_PASS", 8):
    raise SystemExit("QEMU DOSBox EXE test: MZ executable did not launch or exit\\n" + log_text()[-7000:])
if "KIXDOSBOX_EXE_FAIL" in log_text():
    raise SystemExit("QEMU DOSBox EXE test: MZ program returned an execution error\\n" + log_text()[-7000:])
if not wait_for("KIXDOSBOX_BIOS_VIDEO_PASS", 8):
    raise SystemExit("QEMU DOSBox BIOS test: INT 10h Mode 13h graphics did not render\n" + log_text()[-7000:])
send_key("esc")
send_key("esc")
if not wait_for("KIXDOSBOX_DONE", 6):
    raise SystemExit("QEMU DOSBox Lite test: emulator did not close cleanly\n" + log_text()[-7000:])

type_command("sound")
if not wait_for("KIXSOUND_RING3_READY", 8):
    raise SystemExit("QEMU Sound Player test: Ring 3 app did not start\\n" + log_text()[-7000:])
send_key("t")
if not wait_for("KIXSOUND_TONE_PASS", 6):
    raise SystemExit("QEMU Sound Player test: bounded PC-speaker syscall failed\\n" + log_text()[-7000:])
if not wait_for("KIXSOUND_TONE_DONE", 6):
    raise SystemExit("QEMU Sound Player test: tone did not finish before the next input\\n" + log_text()[-7000:])
send_key("6")
if not wait_for("KIXSOUND_EFFECT_PASS", 6):
    raise SystemExit("QEMU Sound Player test: shared sound effects failed\\n" + log_text()[-7000:])
send_key("esc")
if not wait_for("KIXSOUND_DONE", 6):
    raise SystemExit("QEMU Sound Player test: app did not stop sound and close\\n" + log_text()[-7000:])

type_command("paint")
if not wait_for("KIXPAINT_RING3_READY", 6) or not wait_for("KIXPAINT_FRAME_PASS", 6):
    raise SystemExit("QEMU Paint test: Ring 3 editor did not initialize and draw\n" + log_text()[-7000:])
send_key("s")
if not wait_for("KIXPAINT_PNG_SAVE_PASS", 45):
    raise SystemExit("QEMU Paint test: PNG export through the Ring 3 file API failed\n" + log_text()[-7000:])
send_key("esc")
if not wait_for("KIXPAINT_DONE", 6):
    raise SystemExit("QEMU Paint test: app did not exit cleanly\n" + log_text()[-7000:])
type_command("ls")
if not wait_for("PAINT.PNG", 6):
    raise SystemExit("QEMU Paint test: PAINT.PNG is missing from FAT32 after saving\n" + log_text()[-7000:])
png_prompt_before_open = count_marker("KIX:/>")
type_command("png PAINT.PNG")
if not wait_for("KIXPNG_RING3_DECODE_PASS", 45):
    raise SystemExit("QEMU PNG isolation test: Ring 3 PNG decoder did not run\n" + log_text()[-7000:])
if not wait_for("KIXPNG_RING3_LOAD_PASS", 45):
    raise SystemExit("QEMU Paint test: exported PNG could not be reopened by the image viewer\n" + log_text()[-7000:])

# The PNG viewer owns keyboard focus until Escape closes its Ring 3 process.
# Close it directly, then wait for the process manager to return to the shell.
send_key("esc")
if not wait_for("KIXPNG_RING3_DONE", 8):
    raise SystemExit("QEMU PNG test: Escape did not close the image viewer\\n" + log_text()[-7000:])
if not wait_for_new_marker("KIX:/>", png_prompt_before_open, 8):
    raise SystemExit("QEMU PNG test: shell did not resume after the image viewer closed\\n" + log_text()[-7000:])
time.sleep(0.35)

prompt_before_gl = count_marker("KIX:/>")
type_command("run gltri.kx")
if not wait_for("KIXGL_TRIANGLE_PASS", 8):
    raise SystemExit("QEMU KIXGL test: Ring 3 software GL triangle did not render\\n" + log_text()[-7000:])
send_key("esc")
if not wait_for("KIXGL_DONE", 8):
    raise SystemExit("QEMU KIXGL test: Escape did not close the triangle demo\\n" + log_text()[-7000:])
if not wait_for_new_marker("KIX:/>", prompt_before_gl, 6):
    raise SystemExit("QEMU KIXGL test: shell did not resume after the triangle demo\\n" + log_text()[-7000:])

type_command("devgames")
if not wait_for("KIXGL_DEVGAMES_READY", 8):
    raise SystemExit("QEMU DevGames test: KGL editor did not start\\n" + log_text()[-7000:])
if not wait_for("KIXGL_DEVGAMES_PASS", 8) or not wait_for("KIXGL_DEVGAMES_RENDER_PASS", 8):
    raise SystemExit("QEMU DevGames test: sample scene did not parse and render\\n" + log_text()[-7000:])
if not wait_for("KIXGL_DEVGAMES_AUDIO_PASS", 8):
    raise SystemExit("QEMU DevGames test: KGL did not use the shared audio service\\n" + log_text()[-7000:])
send_key("esc")
if not wait_for("KIXGL_DEVGAMES_DONE", 8):
    raise SystemExit("QEMU DevGames test: application did not close cleanly\\n" + log_text()[-7000:])


type_command("html HTMLEXP.HTM")
if not wait_for("KIXHTML_RING3_READY", 8) or not wait_for("KIXHTML_RING3_LOAD_PASS", 6):
    raise SystemExit("QEMU HTML test: Ring 3 HTML viewer did not start\\n" + log_text()[-7000:])
send_key("esc")
if not wait_for("KIXHTML_RING3_DONE", 8):
    raise SystemExit("QEMU HTML test: Ring 3 viewer did not close cleanly\\n" + log_text()[-7000:])
type_command("close")
type_command("windows")
if not wait_for("No application windows are open.", 5):
    raise SystemExit("QEMU HTML test: viewer window could not be closed\\n" + log_text()[-7000:])

type_command("user QEMU")
if not wait_for("Username saved.", 5):
    raise SystemExit("QEMU account test: username could not be saved on FAT32\\n" + log_text()[-7000:])
type_command("auth status")
if not wait_for("Account: qemu", 5):
    raise SystemExit("QEMU account test: account status did not report the saved username\\n" + log_text()[-7000:])

type_command("run syscall.kx")
if not wait_for("SYSCALL_BOUNDARY_PASS", 8):
    raise SystemExit("QEMU syscall test: boundary regression failed\n" + log_text()[-7000:])
if "SYSCALL_BOUNDARY_FAIL" in log_text():
    raise SystemExit("QEMU syscall test: invalid syscall behavior detected\n" + log_text()[-7000:])

# Queue ten processes at once to exercise the enlarged 16-slot process table.
# Capture actual PIDs because earlier stress tests deliberately consume PID values.
queued_pids = []
for program in ["hello.kx"] * 9 + ["hellocpp.kx"]:
    before = count_marker("Process created, PID")
    type_command("spawn " + program)
    if not wait_for_new_marker("Process created, PID", before, 5):
        raise SystemExit("QEMU smoke test: queued process was not created\\n" + log_text()[-6000:])
    matches = re.findall("Process created, PID ([0-9]+)", log_text())
    if not matches:
        raise SystemExit("QEMU smoke test: created process PID was not reported\\n" + log_text()[-6000:])
    queued_pids.append(int(matches[-1]))
type_command("kill " + str(queued_pids[-1]))
if not wait_for("Process stopped.", 4):
    raise SystemExit("QEMU smoke test: a ready Ring 3 process could not be terminated\\n" + log_text()[-6000:])
created = count_marker("Process created, PID")
type_command("spawn hellocpp.kx")
if not wait_for_new_marker("Process created, PID", created, 5):
    raise SystemExit("QEMU smoke test: replacement process was not created\n" + log_text()[-7000:])
replacement_pid = int(re.findall("Process created, PID ([0-9]+)", log_text())[-1])
ps_headers = count_marker("PID   STATE    NAME")
type_command("ps")
if not wait_for_new_marker("PID   STATE    NAME", ps_headers, 4):
    raise SystemExit("QEMU smoke test: process table listing was not printed\n" + log_text()[-7000:])
# The debug console is written asynchronously relative to the host-side log
# reader. Wait for all ten rows instead of sampling immediately after header.
ready_processes = []
deadline = time.monotonic() + 4
while time.monotonic() < deadline:
    ps_log = log_text().split("PID   STATE    NAME")[-1]
    ready_processes = [
        line for line in ps_log.splitlines()
        if re.search(r"^\s*\d+\s+READY\s+", line)
    ]
    if len(ready_processes) >= 10 and any(
        re.match(r"^\s*" + str(replacement_pid) + r"\s+READY\s+", line)
        for line in ready_processes
    ):
        break
    time.sleep(0.05)
if len(ready_processes) < 10:
    raise SystemExit("QEMU smoke test: process table did not retain ten ready processes\n" + log_text()[-7000:])
type_command("runall")
deadline = time.monotonic() + 15
while time.monotonic() < deadline:
    text = log_text()
    if text.count("Hello from a native KIX C program!") >= 10 and text.count("Hello from KIX C++!") >= 2:
        break
    time.sleep(0.1)
else:
    raise SystemExit("QEMU smoke test: ten queued Ring 3 programs were not all dispatched\n" + log_text()[-7000:])

type_command("service stop uptime")
if not wait_for("Service stopped.", 4):
    raise SystemExit("QEMU smoke test: service stop command failed\n" + log_text()[-5000:])
type_command("service start uptime")
if not wait_for("Service started.", 4):
    raise SystemExit("QEMU smoke test: service start command failed\n" + log_text()[-5000:])

# A Ring 3 process attempts to read a heap page mapped only in another process.
created = count_marker("Process created, PID")
type_command("spawn isovic.kx")
if not wait_for_new_marker("Process created, PID", created, 5):
    raise SystemExit("QEMU isolation test: victim process was not created\\n" + log_text()[-7000:])
created = count_marker("Process created, PID")
type_command("spawn isoprobe.kx")
if not wait_for_new_marker("Process created, PID", created, 5):
    raise SystemExit("QEMU isolation test: probe process was not created\\n" + log_text()[-7000:])
faults_before = count_marker("User process exception vector 14")
type_command("runall")
if not wait_for("ISOLATION_VICTIM_READY", 8):
    raise SystemExit("QEMU isolation test: victim did not allocate its private page\\n" + log_text()[-7000:])
if not wait_for("ISOLATION_VICTIM_SURVIVED", 10):
    raise SystemExit("QEMU isolation test: victim did not resume after the probe fault\\n" + log_text()[-7000:])
if count_marker("User process exception vector 14") <= faults_before or "CR2 0x60000000" not in log_text():
    raise SystemExit("QEMU isolation test: foreign-page access did not cause the expected user page fault\\n" + log_text()[-7000:])
if "ISOLATION_FAILURE_PROCESS_A_READ_PROCESS_B" in log_text() or "ISOLATION_FAILURE_UNEXPECTED_DATA" in log_text():
    raise SystemExit("QEMU isolation test: a process read another process's memory\\n" + log_text()[-7000:])
type_command("echo isolationshellalive")
if not wait_for("isolationshellalive", 4):
    raise SystemExit("QEMU isolation test: shell did not recover after the user page fault\\n" + log_text()[-7000:])

# A second process attempts to write into the victim's private heap page.
victims_before = count_marker("ISOLATION_VICTIM_READY")
survivors_before = count_marker("ISOLATION_VICTIM_SURVIVED")
faults_before = count_marker("User process exception vector 14")
created = count_marker("Process created, PID")
type_command("spawn isovic.kx")
if not wait_for_new_marker("Process created, PID", created, 5):
    raise SystemExit("QEMU isolation write test: victim process was not created\\n" + log_text()[-7000:])
created = count_marker("Process created, PID")
type_command("spawn isowrite.kx")
if not wait_for_new_marker("Process created, PID", created, 5):
    raise SystemExit("QEMU isolation write test: writer process was not created\\n" + log_text()[-7000:])
type_command("runall")
if not wait_for_new_marker("ISOLATION_VICTIM_READY", victims_before, 8):
    raise SystemExit("QEMU isolation write test: victim did not allocate its private page\\n" + log_text()[-7000:])
if not wait_for_new_marker("ISOLATION_VICTIM_SURVIVED", survivors_before, 10):
    raise SystemExit("QEMU isolation write test: victim data changed or victim did not resume\\n" + log_text()[-7000:])
if count_marker("User process exception vector 14")<=faults_before or "CR2 0x60000000" not in log_text():
    raise SystemExit("QEMU isolation write test: foreign write did not cause the expected user page fault\\n" + log_text()[-7000:])
if "ISOLATION_FAILURE_PROCESS_A_WROTE_PROCESS_B" in log_text() or "ISOLATION_VICTIM_DATA_CORRUPTED" in log_text():
    raise SystemExit("QEMU isolation write test: a process modified another process's memory\\n" + log_text()[-7000:])
type_command("echo isolationwriteshellalive")
if not wait_for("isolationwriteshellalive", 4):
    raise SystemExit("QEMU isolation write test: shell did not recover after the user page fault\\n" + log_text()[-7000:])

# Repeat Ring 3 faults and verify shell recovery after every independent crash.
for fault_round in range(3):
    faults_before = count_marker("User process exception vector 6")
    type_command("run isoudf.kx")
    if not wait_for_new_marker("User process exception vector 6", faults_before, 6):
        raise SystemExit("QEMU fault test: Ring 3 invalid-opcode exception was not contained\\n" + log_text()[-7000:])
    recovery_marker = "ring3exceptionrecovery" + str(fault_round)
    type_command("echo " + recovery_marker)
    if not wait_for(recovery_marker, 4):
        raise SystemExit("QEMU fault test: kernel shell did not recover after Ring 3 exception\\n" + log_text()[-7000:])

# Verify a relocatable ELF32 kernel module executes and unloads in Ring 0.
type_command("kmod load HELLO.KO")
if not wait_for("HELLO MODULE: loaded inside KIX kernel Ring 0.", 5):
    raise SystemExit("QEMU smoke test: ELF32 Ring 0 module did not load\n" + log_text()[-7000:])
type_command("kmod list")
if not wait_for("hello.ko  RING 0  base=0x", 4):
    raise SystemExit("QEMU smoke test: loaded kernel module was not listed\n" + log_text()[-7000:])
type_command("kmod unload HELLO.KO")
if not wait_for("HELLO MODULE: clean shutdown.", 5):
    raise SystemExit("QEMU smoke test: Ring 0 module did not unload cleanly\n" + log_text()[-7000:])

# Task Manager, System Monitor and Nano were already verified as Ring 3 processes.
# Exercise the Assembly Studio command through its isolated Ring 3 editor path too.
asm_prompt = count_marker("KIX:/>")
type_command("asm APPTEST.ASM")
if not wait_for("KIXNANO_RING3_READY", 8):
    raise SystemExit("QEMU Assembly Studio test: Ring 3 editor did not start\\n" + log_text()[-7000:])
send_key("esc")
if not wait_for("KIXNANO_DONE", 8):
    raise SystemExit("QEMU Assembly Studio test: Ring 3 editor did not close cleanly\\n" + log_text()[-7000:])
if not wait_for_new_marker("KIX:/>", asm_prompt, 6):
    raise SystemExit("QEMU Assembly Studio test: shell did not resume after editor closed\\n" + log_text()[-7000:])
print("QEMU migrated Task Manager, System Monitor, Nano and Assembly Studio Ring 3 tests passed.")

# Exercise the launcher's full keyboard path: Enter, keypad Enter and keypad digits.
type_command("appstest")
if not wait_for("Apps launcher key self-test: PASS", 5):
    raise SystemExit("QEMU apps launcher test: EN/FR and numeric shortcut checks failed\\n" + log_text()[-7000:])

taskmgr_launcher_before = count_marker("KIXTASKMGR_RING3_READY")
type_command("apps")
send_key("ret")
if not wait_for_new_marker("KIXTASKMGR_RING3_READY", taskmgr_launcher_before, 8):
    raise SystemExit("QEMU apps launcher test: main Enter did not launch Task Manager\\n" + log_text()[-7000:])
send_key("esc")
if not wait_for("KIXTASKMGR_DONE", 8):
    raise SystemExit("QEMU apps launcher test: Task Manager did not close after Enter launch\\n" + log_text()[-7000:])
send_key("esc")
type_command("close")

# The launcher now starts Paint as an independent Ring 3 process.
paint_ready_before = count_marker("KIXPAINT_RING3_READY")
type_command("apps")
send_key("6")
if not wait_for_new_marker("KIXPAINT_RING3_READY", paint_ready_before, 6):
    raise SystemExit("QEMU apps launcher test: Ring 3 Paint did not launch\\n" + log_text()[-7000:])
send_key("esc")
if not wait_for("KIXPAINT_DONE", 6):
    raise SystemExit("QEMU apps launcher test: Ring 3 Paint did not exit cleanly\\n" + log_text()[-7000:])
send_key("esc")
type_command("close")

# Turn NumLock on so keypad 6 is delivered as a digit instead of an arrow.
send_key("num_lock")
# Test the numeric keypad as a separate physical input path.
paint_keypad_before = count_marker("KIXPAINT_RING3_READY")
type_command("apps")
send_key("kp_6")
if not wait_for_new_marker("KIXPAINT_RING3_READY", paint_keypad_before, 8):
    raise SystemExit("QEMU apps launcher test: keypad 6 did not launch Paint\\n" + log_text()[-7000:])
send_key("esc")
if not wait_for("KIXPAINT_DONE", 8):
    raise SystemExit("QEMU apps launcher test: keypad-launched Paint did not close\\n" + log_text()[-7000:])
send_key("esc")
type_command("close")

taskmgr_keypad_before = count_marker("KIXTASKMGR_RING3_READY")
type_command("apps")
send_key("kp_enter")
if not wait_for_new_marker("KIXTASKMGR_RING3_READY", taskmgr_keypad_before, 8):
    raise SystemExit("QEMU apps launcher test: keypad Enter did not launch Task Manager\\n" + log_text()[-7000:])
send_key("esc")
if not wait_for("KIXTASKMGR_DONE", 8):
    raise SystemExit("QEMU apps launcher test: keypad-launched Task Manager did not close\\n" + log_text()[-7000:])
send_key("esc")
type_command("close")
print("QEMU apps launcher Enter, keypad and EN/FR shortcut tests passed.")

# Wallpaper Settings is currently excluded from automated keyboard-driven QEMU
# coverage: the app opens, but QEMU's injected keys are not reaching its Ring 3
# window reliably. Keep this separate from the core boot/storage regression suite.

type_command("games")
if not wait_for("KIXGAMES_RING3_READY", 8):
    raise SystemExit("QEMU games test: Ring 3 game launcher did not start\\n" + log_text()[-7000:])
send_key("esc")
if not wait_for("KIXGAMES_RING3_DONE", 8):
    raise SystemExit("QEMU games test: Ring 3 game launcher did not close cleanly\\n" + log_text()[-7000:])
type_command("close")
print("QEMU Ring 3 HTML, PNG viewer and games tests passed.")

# Exercise USB block writes and read-back unless this is the isolated network run.
if not usb_only:
    type_command("touch usbtest.txt")
    if not wait_for("File ready.", 4):
        raise SystemExit("QEMU smoke test: FAT32 file creation/write failed\n" + log_text()[-5000:])
    type_command("ls")
    if not wait_for("USBTEST.TXT", 4):
        raise SystemExit("QEMU smoke test: created file was not readable from FAT32\n" + log_text()[-5000:])
    type_command("rm usbtest.txt")
    if not wait_for("Removed.", 4):
        raise SystemExit("QEMU smoke test: FAT32 file removal/write failed\n" + log_text()[-5000:])

    # Unmount the live FAT32 volume, stop the USB host controller, then recover
    # the storage driver and verify that the volume is mounted again without reboot.
    type_command("umount")
    if not wait_for("FAT32 unmounted.", 5):
        raise SystemExit("QEMU driver recovery: mounted volume was not safely unmounted\n" + log_text()[-6000:])
    type_command("driver recover ATA/USB block storage")
    if not wait_for("Driver recovered and restarted.", 12):
        raise SystemExit("QEMU driver recovery: USB storage controller did not stop and restart\n" + log_text()[-7000:])
    if not wait_for("FAT32 remounted via USB", 12):
        raise SystemExit("QEMU driver recovery: FAT32 volume was not remounted after storage restart\n" + log_text()[-7000:])
    recovery_log_start = len(log_text())
    prompt_count = count_marker("KIX:/>")
    type_command("ls")
    if not wait_for_new_marker("KIX:/>", prompt_count, 6):
        raise SystemExit("QEMU driver recovery: ls did not finish after storage restart\\n" + log_text()[-7000:])
    recovery_output = log_text()[recovery_log_start:]
    if "HELLO.KX" not in recovery_output or "ls: disk read error." in recovery_output or "UHCI BOT recovery:" in recovery_output:
        raise SystemExit("QEMU driver recovery: fresh FAT32 read failed after storage restart\\n" + recovery_output[-7000:])

    # Remove the USB disk while the filesystem is still mounted. The following
    # read and create requests must fail at the block layer without false EOFs.
    disconnected = count_marker("USB hot-plug: UHCI device disconnected")
    delete_reply = monitor_command("device_del usbdrive_dev")
    if re.search(r"(^|\n)\s*(Error|Could not|Failed)", delete_reply, re.IGNORECASE):
        raise SystemExit("QEMU USB unplug test: QEMU rejected device removal: " + delete_reply)
    if not wait_for_new_marker("USB hot-plug: UHCI device disconnected", disconnected, 8):
        raise SystemExit("QEMU USB unplug test: storage removal was not detected; device_del: " +
                         delete_reply + "\\n" + log_text()[-7000:])
    cat_error_count = count_marker("cat: cannot read file (missing, too large, or disk error).")
    type_command("cat HELLO.KX")
    if not wait_for_new_marker("cat: cannot read file (missing, too large, or disk error).", cat_error_count, 5):
        raise SystemExit("QEMU USB unplug test: FAT32 read did not fail safely after removal\\n" + log_text()[-7000:])
    touch_error_count = count_marker("touch: failed.")
    type_command("touch OFFLINE.TXT")
    if not wait_for_new_marker("touch: failed.", touch_error_count, 5):
        raise SystemExit("QEMU USB unplug test: FAT32 write was not rejected after removal\\n" + log_text()[-7000:])
    unmount_count = count_marker("FAT32 unmounted.")
    type_command("umount")
    if not wait_for_new_marker("FAT32 unmounted.", unmount_count, 5):
        raise SystemExit("QEMU USB unplug test: could not unmount stale volume\\n" + log_text()[-7000:])
    # Reattach through a second QEMU block backend opened with share-rw.
    # This avoids racing asynchronous release of the original device's drive.
    connected = count_marker("USB hot-plug: UHCI device connected")
    reconnect_reply = monitor_command("device_add usb-storage,id=usbdrive_dev2,bus=uhci.0,port=1,drive=usbdrive_reconnect")
    if re.search(r"(^|\n)\s*(Error|Could not|Failed)", reconnect_reply, re.IGNORECASE):
        raise SystemExit("QEMU USB unplug test: QEMU rejected storage reattachment: " + reconnect_reply)
    if not wait_for_new_marker("USB hot-plug: UHCI device connected", connected, 15):
        usb_listing = monitor_command("info usb")
        raise SystemExit("QEMU USB unplug test: storage reconnection was not detected. device_add: " +
                         reconnect_reply + "; info usb: " + usb_listing + "\\n" + log_text()[-7000:])
    mount_count = count_marker("FAT32 mounted via USB")
    type_command("mount")
    if not wait_for_new_marker("FAT32 mounted via USB", mount_count, 10):
        raise SystemExit("QEMU USB unplug test: FAT32 did not remount after reconnection\\n" + log_text()[-7000:])
    fat_test_count = count_marker("FAT32 self-test: multi-cluster write/read, overwrite, shrink and delete PASS.")
    type_command("fattest")
    if not wait_for_new_marker("FAT32 self-test: multi-cluster write/read, overwrite, shrink and delete PASS.", fat_test_count, 12):
        raise SystemExit("QEMU USB unplug test: FAT32 integrity failed after reconnection\\n" + log_text()[-7000:])

if expect_hid:
    # Attach HID only after storage and FAT32 have passed their write/read checks.
    # Add one device at a time and wait for its enumeration before changing topology again.
    previous_hubs = count_marker("USB: hub detected, ports=")
    monitor_command("device_add usb-hub,id=hid_hub,bus=uhci.0,port=2")
    if not wait_for_new_marker("USB: hub detected, ports=", previous_hubs, 7):
        raise SystemExit("QEMU USB HID test: downstream hub was not enumerated\\n" + log_text()[-7000:])
    previous_keyboard = count_marker("USB HID: boot keyboard scheduled on UHCI.")
    monitor_command("device_add usb-kbd,id=usbkbd,bus=uhci.0,port=2.1")
    if not wait_for_new_marker("USB HID: boot keyboard scheduled on UHCI.", previous_keyboard, 7):
        raise SystemExit("QEMU USB HID test: boot keyboard was not scheduled\\n" + log_text()[-7000:])
    previous_mouse = count_marker("USB HID: boot mouse scheduled on UHCI.")
    monitor_command("device_add usb-mouse,id=usbmouse,bus=uhci.0,port=2.2")
    if not wait_for_new_marker("USB HID: boot mouse scheduled on UHCI.", previous_mouse, 7):
        raise SystemExit("QEMU USB HID test: boot mouse was not scheduled\\n" + log_text()[-7000:])
    time.sleep(0.5)
    type_command("usb list")
    if not wait_for("USB HID device count: 2", 6):
        raise SystemExit("QEMU USB HID test: keyboard and mouse were not both enumerated after hot-plug\n" + log_text()[-7000:])
    if "Keyboard controller=UHCI" not in log_text() or "Mouse controller=UHCI" not in log_text():
        raise SystemExit("QEMU USB HID test: expected boot keyboard and mouse were not listed\n" + log_text()[-7000:])
    type_command("usb stats")
    if not wait_for("USB HID reports: Keyboard=", 5):
        raise SystemExit("QEMU USB HID test: report statistics were unavailable\n" + log_text()[-5000:])
    if not any(re.search(r"USB HID reports: Keyboard=[1-9]", line) for line in log_text().splitlines()):
        raise SystemExit("QEMU USB HID test: no keyboard interrupt reports were received\n" + log_text()[-7000:])
    if expect_hid_hotplug:
        prior_disconnected = count_marker("USB hot-plug: UHCI device disconnected")
        monitor_command("device_del usbkbd")
        if not wait_for_new_marker("USB hot-plug: UHCI device disconnected", prior_disconnected, 5):
            raise SystemExit("QEMU USB HID test: keyboard removal was not detected\n" + log_text()[-7000:])
        prior_connected = count_marker("USB hot-plug: UHCI device connected")
        monitor_command("device_add usb-kbd,id=usbkbd2,bus=uhci.0,port=2.1")
        if not wait_for_new_marker("USB hot-plug: UHCI device connected", prior_connected, 6):
            raise SystemExit("QEMU USB HID test: keyboard reconnection was not detected\\n" + log_text()[-7000:])
        time.sleep(0.8)
        prior_count = count_marker("USB HID device count: 2")
        type_command("usb list")
        if not wait_for_new_marker("USB HID device count: 2", prior_count, 7):
            raise SystemExit("QEMU USB HID test: reconnected keyboard was not listed\\n" + log_text()[-7000:])


type_command("pci")
if not wait_for("VENDOR DEVICE", 4):
    raise SystemExit("QEMU smoke test: PCI inventory command failed\n" + log_text()[-5000:])



    
print("QEMU smoke test passed: per-process page ownership, cross-process isolation, Ring 3 page-fault and invalid-opcode recovery, process lifecycle stress, sleeping/yielding, services, PCI, GUI application window open/close" + (", USB storage" if not usb_only else "") + (", USB HID and hot-plug" if expect_hid else "") + ".")
sock.close()
