#!/usr/bin/env python3
"""Generates the sound effects of the UI into romfs/sounds.

The generated WAV files are committed, so this only has to be run when the sounds change.
It needs nothing but Python. The file name is the name to give to PlaySound() in callbacks.js.
"""

import math
import os
import struct
import wave

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(HERE, "..", "romfs", "sounds")
RATE = 44100


def save(name, samples):
    os.makedirs(OUT, exist_ok=True)
    with wave.open(os.path.join(OUT, name + ".wav"), "wb") as f:
        f.setnchannels(1)
        f.setsampwidth(2)
        f.setframerate(RATE)
        f.writeframes(b"".join(struct.pack("<h", int(max(-1.0, min(1.0, s)) * 32767)) for s in samples))


def tone(freq, seconds, decay, level=0.8, harmonic=0.0):
    """A sine with an exponential decay and a short fade in, which avoids a click at the start"""
    count = int(RATE * seconds)
    out = []
    for i in range(count):
        t = i / RATE
        s = math.sin(2 * math.pi * freq * t) + harmonic * math.sin(2 * math.pi * freq * 2 * t)
        out.append(s / (1 + harmonic) * math.exp(-t / decay) * min(1.0, i / 60) * level)
    return out


def silence(seconds):
    return [0.0] * int(RATE * seconds)


# A soft tick for taps
save("click", tone(1800, 0.035, 0.008, 0.6))

# Three short beeps, twice
beeps = tone(988, 0.16, 0.5, 0.7, 0.3) + silence(0.09)
alarm = []
for _ in range(2):
    alarm += (beeps * 3) + silence(0.35)
save("alarm", alarm)
