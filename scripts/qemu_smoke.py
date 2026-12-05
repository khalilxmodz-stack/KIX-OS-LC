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

deadline = time.monotonic() + 20
while time.monotonic() < deadline:
    if "KIX:/>" in log_text():
        break
    time.sleep(0.1)
else:
    raise SystemExit("QEMU smoke test: kernel shell prompt was not reached")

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

if "FAT32: mounted via USB UHCI BOT" not in log_text():
    raise SystemExit("QEMU smoke test: USB drive was not mounted; debug log follows\n" + log_text()[-5000:])

type_command("run hello.kx")
if not wait_for("Hello from a native KIX C program!"):
    raise SystemExit("QEMU smoke test: C program did not run; debug log follows\n" + log_text()[-5000:])

type_command("run hellocpp.kx")
if not wait_for("Hello from KIX C++!"):
    raise SystemExit("QEMU smoke test: C++ program did not run; debug log follows\n" + log_text()[-5000:])

print("QEMU smoke test passed: USB/FAT32 boot and KX32 C/C++ programs.")
sock.close()
