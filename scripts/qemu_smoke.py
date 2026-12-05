#!/usr/bin/env python3
import socket
import sys
import time
from pathlib import Path

monitor_path = Path(sys.argv[1])
log_path = Path(sys.argv[2])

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

for marker in ("Paging: enabled;", "GDT/TSS/IDT:", "Process manager: ready", "FAT32: mounted via USB UHCI BOT"):
    if marker not in log_text():
        raise SystemExit("QEMU smoke test: missing boot marker: " + marker + "\n" + log_text()[-5000:])

sock = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
for _ in range(100):
    try:
        sock.connect(str(monitor_path))
        break
    except (FileNotFoundError, ConnectionRefusedError):
        time.sleep(0.1)
else:
    raise SystemExit("QEMU smoke test: QEMU monitor did not become available")

time.sleep(0.2)
sock.settimeout(0.2)
try:
    sock.recv(4096)
except (socket.timeout, OSError):
    pass

def type_command(text):
    mapping = {" ": "spc", ".": "dot", "-": "minus", "_": "underscore"}
    for char in text.lower():
        key = mapping.get(char, char)
        sock.sendall(("sendkey " + key + "\n").encode("ascii"))
        time.sleep(0.12)
    sock.sendall(b"sendkey ret\n")
    time.sleep(0.3)

def wait_for(marker, seconds=8):
    end = time.monotonic() + seconds
    while time.monotonic() < end:
        if marker in log_text():
            return True
        time.sleep(0.1)
    return False

type_command("run hello.kx")
if not wait_for("Hello from a native KIX C program!"):
    raise SystemExit("QEMU smoke test: Ring 3 C program did not run\n" + log_text()[-5000:])

type_command("run hellocpp.kx")
if not wait_for("Hello from KIX C++!"):
    raise SystemExit("QEMU smoke test: Ring 3 C++ program did not run\n" + log_text()[-5000:])

# Queue two processes before entering the scheduler to exercise process creation and dispatch.
type_command("spawn hello.kx")
type_command("spawn hellocpp.kx")
type_command("ps")
if not wait_for("READY", 4):
    raise SystemExit("QEMU smoke test: ready process state was not listed\n" + log_text()[-5000:])
type_command("runall")
deadline = time.monotonic() + 10
while time.monotonic() < deadline:
    text = log_text()
    if text.count("Hello from a native KIX C program!") >= 2 and text.count("Hello from KIX C++!") >= 2:
        break
    time.sleep(0.1)
else:
    raise SystemExit("QEMU smoke test: queued Ring 3 programs were not both dispatched\n" + log_text()[-5000:])

type_command("service stop uptime")
if not wait_for("Service stopped.", 4):
    raise SystemExit("QEMU smoke test: service stop command failed\n" + log_text()[-5000:])
type_command("service start uptime")
if not wait_for("Service started.", 4):
    raise SystemExit("QEMU smoke test: service start command failed\n" + log_text()[-5000:])

# The workflow attaches a QEMU-emulated RTL8139 adapter.
if "RTL8139: device ready; 10/100 Ethernet polling mode." not in log_text():
    raise SystemExit("QEMU smoke test: RTL8139 driver did not initialize\n" + log_text()[-5000:])
type_command("net info")
if not wait_for("Network driver: RTL8139 active", 4) or not wait_for("MAC:", 4):
    raise SystemExit("QEMU smoke test: network status command failed\n" + log_text()[-5000:])
type_command("net config 10.0.2.15 255.255.255.0 10.0.2.2")
if not wait_for("IPv4 configuration applied (RAM only).", 4):
    raise SystemExit("QEMU smoke test: static IPv4 configuration failed\n" + log_text()[-5000:])

print("QEMU smoke test passed: paging, Ring 3 C/C++, scheduling, services, PCI and RTL8139 IPv4 setup.")
sock.close()
