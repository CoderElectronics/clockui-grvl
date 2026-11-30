#!/usr/bin/env python3
"""Generates the sound effects of the UI into romfs/sounds.

The generated WAV files are committed, so this only has to be run when the sounds change.
It needs nothing but Python. The file name is the name to give to PlaySound() in callbacks.js.
The alarm tones are the tone_* files, which the TONES list of callbacks.js names. A ringing alarm plays its
tone again and again, so each one ends in a short silence.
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


def mix(*parts):
    """Adds the sounds, each one starting at its own time: parts are (start in seconds, samples)"""
    length = max(int(RATE * start) + len(samples) for start, samples in parts)
    out = [0.0] * length
    for start, samples in parts:
        offset = int(RATE * start)
        for i, s in enumerate(samples):
            out[offset + i] += s
    return out


def bell(freq, seconds, decay, level=0.4):
    """A struck bell: partials that are not whole multiples of the pitch, the higher ones dying sooner"""
    parts = [(0.0, tone(freq * ratio, seconds, decay * fade, level * gain))
             for ratio, fade, gain in ((1.0, 1.0, 1.0), (2.76, 0.5, 0.45), (5.4, 0.25, 0.2))]
    return mix(*parts)


def marimba(freq, seconds=0.5, level=0.55):
    """A wooden bar: a sine with a fourth partial that is gone in a flash"""
    return mix((0.0, tone(freq, seconds, 0.16, level)), (0.0, tone(freq * 4, seconds, 0.03, level * 0.35)))


def chirp(start, end, seconds, level=0.5):
    """A bird call: a sine that slides from one pitch to another, rising and falling in loudness"""
    count = int(RATE * seconds)
    out = []
    phase = 0.0
    for i in range(count):
        t = i / count
        freq = start + (end - start) * t
        phase += 2 * math.pi * freq / RATE
        out.append(math.sin(phase) * math.sin(math.pi * t) * level)
    return out


def scale(samples, factor):
    return [s * factor for s in samples]


# A soft tick for taps
save("click", tone(1800, 0.035, 0.008, 0.6))

# Classic: three short beeps, twice
beeps = tone(988, 0.16, 0.5, 0.7, 0.3) + silence(0.09)
classic = []
for _ in range(2):
    classic += (beeps * 3) + silence(0.35)
save("tone_classic", classic)

# Chime: a rising bell phrase, E5 G5 C6, twice
E5, G5, C5, C6, E6 = 659.25, 783.99, 523.25, 1046.5, 1318.5
phrase = mix((0.0, bell(E5, 1.8, 0.5)), (0.45, bell(G5, 1.8, 0.5)), (0.9, bell(C6, 2.4, 0.6)))
chime = phrase + silence(0.6) + phrase + silence(0.8)
save("tone_chime", chime)

# Sunrise: a rising arpeggio that gets louder, so that it wakes up gently
rise = []
for level in (0.25, 0.4, 0.6, 0.8):
    for freq in (C5, E5, G5, C6, E6):
        rise += tone(freq, 0.32, 0.3, level, 0.25)
    rise += silence(0.5)
save("tone_sunrise", rise)

# Pulse: quick double pulses in a low and a high pitch, like a radar
pulse = []
for _ in range(4):
    for freq in (660, 880):
        pulse += tone(freq, 0.11, 0.2, 0.7, 0.5) + silence(0.07)
    pulse += silence(0.45)
save("tone_pulse", pulse)

# Marimba: a falling and a rising run of wooden notes
fall = [marimba(f) for f in (G5, E5, C5)]
up = [marimba(f) for f in (C5, E5, G5)]
runs = mix(*[(i * 0.2, scale(n, 0.9)) for i, n in enumerate(fall)]) + silence(0.5)
runs += mix(*[(i * 0.2, scale(n, 0.9)) for i, n in enumerate(up)]) + silence(0.9)
save("tone_marimba", runs + runs)

# Birdsong: groups of quick chirps, a call and an answer at a lower pitch, that get louder like Sunrise
song = []
for level in (0.35, 0.55, 0.75):
    call = []
    for start, end in ((2600, 3400), (2600, 3400), (3600, 2800)):
        call += chirp(start, end, 0.09, level) + silence(0.05)
    answer = []
    for start, end in ((2200, 2900), (3000, 2300)):
        answer += chirp(start, end, 0.12, level * 0.8) + silence(0.07)
    song += call + silence(0.25) + answer + silence(0.7)
save("tone_birdsong", song)
