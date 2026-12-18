#!/usr/bin/env python3
import re
import select
import socket
import sys
import time
from pathlib import Path

monitor_path=Path(sys.argv[1])
log_path=Path(sys.argv[2])
usb_only="--usb-only" in sys.argv[3:]
expect_companion="--expect-ehci-companion" in sys.argv[3:]
expect_hid="--expect-hid" in sys.argv[3:]
expect_hid_hotplug="--expect-hid-hotplug" in sys.argv[3:]

def log_text():
    try:return log_path.read_text(encoding="latin-1")
    except FileNotFoundError:return ""
def count_marker(marker):return log_text().count(marker)
deadline=time.monotonic()+25
while time.monotonic()<deadline:
    if "KIX:/>" in log_text():break
    time.sleep(0.1)
else:raise SystemExit("QEMU shell prompt not reached\n"+log_text()[-5000:])
for marker in ("Paging: enabled;","GDT/TSS/IDT:","Process manager: ready"):
    if marker not in log_text():raise SystemExit("Missing boot marker: "+marker+"\n"+log_text()[-5000:])
if "FAT32: mounted via USB " not in log_text():raise SystemExit("FAT32 USB volume not mounted\n"+log_text()[-5000:])
if "GUI: VBE RGB" not in log_text() or "GUI: off-screen backbuffer enabled" not in log_text():
    raise SystemExit("Framebuffer GUI did not initialize\n"+log_text()[-5000:])
if "KIX_DISPLAY_720P_PASS" not in log_text() and "KIX_DISPLAY_FALLBACK:" not in log_text():
    raise SystemExit("Framebuffer mode was not reported")
if "KIX_UNICODE_FONT_AVAILABLE" not in log_text():raise SystemExit("Unicode font atlas missing\n"+log_text()[-5000:])
if expect_companion:
    for marker in ("USB EHCI: scanning PCI for USB 2.0 controllers...",
                   "USB: scanning PCI for UHCI controller...","USB: hub detected, ports="):
        if marker not in log_text():raise SystemExit("USB companion marker missing: "+marker+"\n"+log_text()[-5000:])

sock=socket.socket(socket.AF_UNIX,socket.SOCK_STREAM)
for _ in range(100):
    try:sock.connect(str(monitor_path));break
    except (FileNotFoundError,ConnectionRefusedError):time.sleep(0.1)
else:raise SystemExit("QEMU monitor unavailable")
sock.settimeout(0.2)
def read_response(timeout=2.0):
    data=bytearray();end=time.monotonic()+timeout;last=time.monotonic();prompt=False
    while time.monotonic()<end:
        readable,_,_=select.select([sock],[],[],0.05)
        if not readable:
            if prompt and time.monotonic()-last>=0.05:break
            continue
        try:chunk=sock.recv(65536)
        except socket.timeout:continue
        if not chunk:break
        data.extend(chunk);last=time.monotonic();prompt=b"(qemu)" in data
    return data.decode("latin-1",errors="ignore")
def drain():
    while True:
        readable,_,_=select.select([sock],[],[],0.02)
        if not readable:return
        try:
            if not sock.recv(65536):return
        except (socket.timeout,OSError):return
read_response(1.0)
def send_key(key,delay=0.06):
    sock.sendall(("sendkey "+key+" 35\n").encode("ascii"))
    if delay:time.sleep(delay)
def command(text,key_delay=0.06):
    mapping={" ":"spc",".":"dot","-":"minus","_":"underscore","/":"slash"}
    for char in text.lower():send_key(mapping.get(char,char),key_delay)
    send_key("ret",key_delay);read_response(1.0)
def wait(marker,seconds=8):
    end=time.monotonic()+seconds
    while time.monotonic()<end:
        if marker in log_text():return True
        time.sleep(0.1)
    return False
def wait_new(marker,previous,seconds=8):
    end=time.monotonic()+seconds
    while time.monotonic()<end:
        if count_marker(marker)>previous:return True
        time.sleep(0.1)
    return False
def monitor(text):
    drain();sock.sendall((text+"\n").encode("ascii"));return read_response(3.0)

if usb_only:
    command("ls")
    if not wait("FILES.KX",5) or not wait("NANO.KX",5) or not wait("TCC.KX",5) or not wait("LIBTCC1.A",5) or not wait("TCCDEFS.H",5) or not wait("STDIO.H",5) or not wait("HELLO.C",5) or not wait("HELLO.ELF",5) or not wait("TCCHELLO.C",5):raise SystemExit("Essential USB files missing\n"+log_text()[-7000:])
    command("touch USBCHK.TXT")
    if not wait("File ready.",5):raise SystemExit("FAT32 create failed\n"+log_text()[-7000:])
    command("ls")
    if not wait("USBCHK.TXT",5):raise SystemExit("Created file not listed\n"+log_text()[-7000:])
    command("rm USBCHK.TXT")
    if not wait("Removed.",5):raise SystemExit("FAT32 delete failed\n"+log_text()[-7000:])
    print("QEMU USB topology test passed: USB enumeration and FAT32 file operations.")
    sock.close();raise SystemExit(0)

command("fattest")
if not wait("FAT32 self-test: multi-cluster write/read, overwrite, shrink and delete PASS.",15):
    raise SystemExit("FAT32 integrity test failed\n"+log_text()[-7000:])
if "PS/2 mouse: polling enabled." not in log_text():raise SystemExit("PS/2 mouse did not initialize\n"+log_text()[-7000:])
monitor("mouse_move 40 30");time.sleep(0.2);monitor("mouse_move 24 18")
command("mouse stats")
if not wait("PS/2 mouse reports:",5):raise SystemExit("Mouse diagnostics unavailable\n"+log_text()[-7000:])
if not any(re.search(r"PS/2 mouse reports: [1-9][0-9]*",line) for line in log_text().splitlines()):
    raise SystemExit("No PS/2 mouse packets received\n"+log_text()[-7000:])
for cmd,marker,timeout in (
    ("mouse test","Mouse protocol self-test: PASS",6),
    ("keymap test","Keyboard layout self-test: PASS",6),
    ("pmmtest","PMM fault-injection self-test: PASS",8),
    ("heaptest","Heap allocator self-test: PASS",8),
    ("fonttest","KIX Unicode BMP font self-test: PASS",60),
    ("vmtest","Paging self-test: PASS",10),
    ("restest","Resource manager self-test: PASS",20),
    ("proctest","Process lifecycle self-test: PASS",40),
    ("drivertest","Driver framework self-test: PASS",8),
):
    command(cmd)
    if not wait(marker,timeout):raise SystemExit("QEMU "+cmd+" failed\n"+log_text()[-7000:])
if "AC97: PCM output ready" not in log_text():raise SystemExit("AC97 codec did not initialize\n"+log_text()[-5000:])
command("mem")
if not wait("Total managed pages:",5) or not wait("Heap reserved bytes:",5):raise SystemExit("Memory diagnostics failed\n"+log_text()[-6000:])
command("drivers")
if not wait("ATA/USB block storage",5):raise SystemExit("Driver registry missing ATA/USB storage\n"+log_text()[-7000:])
command("pci")
if not wait("VENDOR DEVICE",5):raise SystemExit("PCI inventory command failed\n"+log_text()[-7000:])

command("run hello.elf")
if not wait("KIX_NATIVE_ELF_RING3_PASS",10):raise SystemExit("Native ELF32 C sample did not run\n"+log_text()[-7000:])

command("tcc tcchello.c")
for marker in ("KIX_TINYCC_RING3_READY","KIX_TINYCC_COMPILE_PASS","KIX_TINYCC_RUN_PASS","KIX_TINYCC_OUTPUT_CAPTURED"):
    if not wait(marker,20):raise SystemExit("TinyCC Ring 3 compile/run failed at "+marker+"\\n"+log_text()[-9000:])
send_key("esc")
if not wait("KIX_TINYCC_DONE",10):raise SystemExit("TinyCC output window did not close\\n"+log_text()[-9000:])

nano_prompt=count_marker("KIX:/>")
command("nano tcchello.c")
if not wait("KIXNANO_RING3_READY",8):raise SystemExit("Nano did not start\\n"+log_text()[-7000:])
send_key("ctrl-r")
for marker in ("KIXNANO_TCC_START_PASS","KIX_TINYCC_RING3_READY","KIX_TINYCC_COMPILE_PASS","KIX_TINYCC_RUN_PASS","KIX_TINYCC_OUTPUT_CAPTURED"):
    if not wait(marker,20):raise SystemExit("Nano Run did not launch TinyCC at "+marker+"\\n"+log_text()[-9000:])
send_key("esc")
if not wait("KIX_TINYCC_DONE",10):raise SystemExit("TinyCC output window did not close after Nano Run\\n"+log_text()[-9000:])
send_key("esc")
if not wait("KIXNANO_DONE",8) or not wait_new("KIX:/>",nano_prompt,8):raise SystemExit("Nano did not exit cleanly after TinyCC Run\\n"+log_text()[-9000:])
files_prompt=count_marker("KIX:/>")
command("files")
if not wait("KIXFILES_RING3_READY",8):raise SystemExit("File Manager did not start\n"+log_text()[-7000:])
send_key("esc")
if not wait("KIXFILES_DONE",8) or not wait_new("KIX:/>",files_prompt,8):raise SystemExit("File Manager did not exit cleanly\n"+log_text()[-7000:])

if expect_hid:
    previous_hubs=count_marker("USB: hub detected, ports=")
    monitor("device_add usb-hub,id=hid_hub,bus=uhci.0,port=2")
    if not wait_new("USB: hub detected, ports=",previous_hubs,7):raise SystemExit("USB HID hub not enumerated\n"+log_text()[-7000:])
    previous_keyboard=count_marker("USB HID: boot keyboard scheduled on UHCI.")
    monitor("device_add usb-kbd,id=usbkbd,bus=uhci.0,port=2.1")
    if not wait_new("USB HID: boot keyboard scheduled on UHCI.",previous_keyboard,7):raise SystemExit("USB keyboard not scheduled\n"+log_text()[-7000:])
    previous_mouse=count_marker("USB HID: boot mouse scheduled on UHCI.")
    monitor("device_add usb-mouse,id=usbmouse,bus=uhci.0,port=2.2")
    if not wait_new("USB HID: boot mouse scheduled on UHCI.",previous_mouse,7):raise SystemExit("USB mouse not scheduled\n"+log_text()[-7000:])
    time.sleep(0.5);command("usb list")
    if not wait("USB HID device count: 2",6):raise SystemExit("USB HID devices not enumerated\n"+log_text()[-7000:])
    if "Keyboard controller=UHCI" not in log_text() or "Mouse controller=UHCI" not in log_text():
        raise SystemExit("USB HID keyboard/mouse details missing\n"+log_text()[-7000:])
    command("usb stats")
    if not wait("USB HID reports: Keyboard=",5):raise SystemExit("USB HID statistics missing\n"+log_text()[-5000:])
    if not any(re.search(r"USB HID reports: Keyboard=[1-9]",line) for line in log_text().splitlines()):
        raise SystemExit("No USB keyboard reports received\n"+log_text()[-7000:])
    if expect_hid_hotplug:
        prior=count_marker("USB hot-plug: UHCI device disconnected")
        monitor("device_del usbkbd")
        if not wait_new("USB hot-plug: UHCI device disconnected",prior,5):raise SystemExit("USB keyboard removal not detected\n"+log_text()[-7000:])
        prior=count_marker("USB hot-plug: UHCI device connected")
        monitor("device_add usb-kbd,id=usbkbd2,bus=uhci.0,port=2.1")
        if not wait_new("USB hot-plug: UHCI device connected",prior,6):raise SystemExit("USB keyboard reconnection not detected\n"+log_text()[-7000:])
        time.sleep(0.8);prior=count_marker("USB HID device count: 2");command("usb list")
        if not wait_new("USB HID device count: 2",prior,7):raise SystemExit("Reconnected keyboard missing\n"+log_text()[-7000:])

command("windows")
if not wait("No application windows are open.",5):raise SystemExit("GUI windows leaked\n"+log_text()[-7000:])
command("ls")
if not wait("HELLO.C",5):raise SystemExit("C source example missing from FAT32 volume\n"+log_text()[-7000:])
print("QEMU essential app tests passed: boot, FAT32, File Manager, Nano C editing and Run button, TinyCC compile/run in Ring 3, native ELF32 execution, USB HID.")
sock.close()
