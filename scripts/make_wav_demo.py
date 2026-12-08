#!/usr/bin/env python3
"""Generate a short 48 kHz, 16-bit stereo PCM WAV fixture for AC97 smoke tests."""
import math
import struct
import sys
import wave

path = sys.argv[1] if len(sys.argv) > 1 else "KIXDEMO.WAV"
rate = 48000
frames = int(rate * 0.22)
with wave.open(path, "wb") as wav:
    wav.setnchannels(2)
    wav.setsampwidth(2)
    wav.setframerate(rate)
    data = bytearray()
    for i in range(frames):
        envelope = min(1.0, i / 300.0, (frames - i) / 500.0)
        sample = int(math.sin(2.0 * math.pi * 660.0 * i / rate) * 6000.0 * max(0.0, envelope))
        data.extend(struct.pack("<hh", sample, sample))
    wav.writeframes(data)
print(f"Created {path}: {frames} stereo frames at {rate} Hz")
