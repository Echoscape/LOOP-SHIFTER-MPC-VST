#!/usr/bin/env python3
"""Writes the small folder tree browse_test.cpp expects: drives/TestDrive/... and drives/Other."""
import math, os, struct, wave

def wav(path, secs, hz, sr=44100, ch=2):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    w = wave.open(path, "wb"); w.setnchannels(ch); w.setsampwidth(2); w.setframerate(sr)
    data = bytearray()
    for i in range(int(secs * sr)):
        v = int(12000 * math.sin(2 * math.pi * hz * i / sr))
        data += struct.pack("<" + "h" * ch, *([v] * ch))
    w.writeframes(bytes(data)); w.close()

wav("drives/TestDrive/top.wav", 1.0, 330)
wav("drives/TestDrive/Drums/Loop 10 - 2 bars.wav", 4.0, 220)
wav("drives/TestDrive/Drums/Loop 2 - 1 bar.wav", 2.0, 440, sr=48000, ch=1)
wav("drives/TestDrive/Drums/Fills/fill.wav", 0.5, 660)
os.makedirs("drives/TestDrive/Melodic", exist_ok=True)
open("drives/TestDrive/notes.txt", "w").write("not a WAV\n")
os.makedirs("drives/Other", exist_ok=True)
