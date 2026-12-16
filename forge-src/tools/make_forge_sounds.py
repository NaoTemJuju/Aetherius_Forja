#!/usr/bin/env python3
"""AETHERIUS - FORJA: Sintetiza os efeitos sonoros WAV (48 kHz, mono, 16-bit) da ferraria.

Python puro (sem numpy). Gera:
  - hammer_hot_0..5.wav  : martelada encorpada em metal incandescente
  - hammer_cold_0..3.wav : tinido metalico agudo (metal frio / erro)
  - tongs_0..3.wav       : clique metalico da tenaz
  - quench_0..3.wav      : mergulho com chiado de vapor na tina
  - loop_quench.wav      : chiado continuo da tempera (loop suave)
  - crack.wav            : trinca seca quando a peca racha
"""
import math
import os
import random
import struct
import wave

HERE = os.path.dirname(os.path.abspath(__file__))
MOD_ROOT = os.path.abspath(os.path.join(HERE, "..", ".."))
OUT = os.path.join(MOD_ROOT, "Data", "SKSE", "Plugins", "AetheriusForja", "Sounds")
SR = 48000


def write_wav(name, samples):
    os.makedirs(OUT, exist_ok=True)
    peak = max((abs(s) for s in samples), default=1.0) or 1.0
    scale = min(1.0, 0.92 / peak)
    data = bytearray()
    for s in samples:
        v = max(-1.0, min(1.0, s * scale))
        data += struct.pack("<h", int(v * 32767.0))
    path = os.path.join(OUT, name + ".wav")
    with wave.open(path, "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(SR)
        w.writeframes(bytes(data))
    print(f"wrote {name}.wav ({len(samples)/SR:.2f}s)")


def synth_hammer_hot(rng, idx):
    dur = 0.65
    n = int(dur * SR)
    base_f = 520.0 + idx * 24.0 + rng.uniform(-12.0, 12.0)
    modes = [
        (base_f * 1.00, 0.55, 0.19),
        (base_f * 1.62, 0.36, 0.14),
        (base_f * 2.41, 0.25, 0.10),
        (base_f * 3.18, 0.14, 0.06),
        (165.0 + idx * 6.0, 0.62, 0.055),  # corpo grave da bigorna
    ]
    out = [0.0] * n
    lp = 0.0
    for i in range(n):
        t = i / SR
        att = min(1.0, t / 0.002)
        v = 0.0
        for f, amp, dec in modes:
            v += amp * math.sin(2.0 * math.pi * f * t) * math.exp(-t / dec)
        # transiente de impacto
        if t < 0.025:
            lp = lp * 0.6 + rng.uniform(-1.0, 1.0) * 0.4
            v += lp * 0.65 * math.exp(-t / 0.007)
        out[i] = v * att
    return out


def synth_hammer_cold(rng, idx):
    dur = 0.55
    n = int(dur * SR)
    base_f = 1180.0 + idx * 65.0
    modes = [
        (base_f * 1.00, 0.55, 0.22),
        (base_f * 1.47, 0.40, 0.18),
        (base_f * 2.13, 0.28, 0.11),
        (base_f * 2.89, 0.20, 0.07),
    ]
    out = [0.0] * n
    for i in range(n):
        t = i / SR
        att = min(1.0, t / 0.001)
        v = 0.0
        for f, amp, dec in modes:
            v += amp * math.sin(2.0 * math.pi * f * t) * math.exp(-t / dec)
        if t < 0.015:
            v += rng.uniform(-0.5, 0.5) * math.exp(-t / 0.004)
        out[i] = v * att
    return out


def synth_tongs(rng, idx):
    dur = 0.22
    n = int(dur * SR)
    f1 = 1650.0 + idx * 90.0
    f2 = 2420.0 + idx * 110.0
    out = [0.0] * n
    for i in range(n):
        t = i / SR
        e = min(1.0, t / 0.001) * math.exp(-t / 0.038)
        v = (0.55 * math.sin(2.0 * math.pi * f1 * t) + 0.35 * math.sin(2.0 * math.pi * f2 * t)) * e
        if t < 0.01:
            v += rng.uniform(-0.4, 0.4) * math.exp(-t / 0.003)
        out[i] = v
    return out


def synth_quench(rng, idx):
    dur = 1.15
    n = int(dur * SR)
    out = [0.0] * n
    lp1 = lp2 = 0.0
    for i in range(n):
        t = i / SR
        w = rng.uniform(-1.0, 1.0)
        # bandpass grosseiro (chiado agudo + borbulhar grave)
        lp1 = lp1 * 0.72 + w * 0.28
        hp = w - lp1
        lp2 = lp2 * 0.94 + w * 0.06
        env = min(1.0, t / 0.025) * math.exp(-t / (0.48 + idx * 0.04))
        bubble = 0.22 * math.sin(2.0 * math.pi * (95.0 + 35.0 * math.sin(t * 22.0)) * t) * math.exp(-t / 0.35)
        out[i] = (hp * 0.75 + lp2 * 0.35 + bubble) * env
    return out


def synth_loop_quench(rng):
    dur = 1.6
    n = int(dur * SR)
    raw = [0.0] * n
    lp = 0.0
    for i in range(n):
        t = i / SR
        w = rng.uniform(-1.0, 1.0)
        lp = lp * 0.74 + w * 0.26
        hp = w - lp
        mod = 0.85 + 0.15 * math.sin(2.0 * math.pi * 2.5 * t)
        raw[i] = hp * 0.65 * mod
    # crossfade nos extremos para loop sem estalo
    fade = int(0.12 * SR)
    for i in range(fade):
        a = i / fade
        raw[i] = raw[i] * a + raw[n - fade + i] * (1.0 - a)
    return raw[: n - fade]


def synth_crack(rng):
    dur = 0.42
    n = int(dur * SR)
    out = [0.0] * n
    for i in range(n):
        t = i / SR
        snap1 = rng.uniform(-1.0, 1.0) * math.exp(-t / 0.012)
        snap2 = (rng.uniform(-0.8, 0.8) * math.exp(-(t - 0.045) / 0.018)) if t > 0.045 else 0.0
        ring = 0.38 * math.sin(2.0 * math.pi * 1840.0 * t) * math.exp(-t / 0.09)
        out[i] = snap1 + snap2 + ring
    return out


def main():
    rng = random.Random(2026)
    for i in range(6):
        write_wav(f"hammer_hot_{i}", synth_hammer_hot(rng, i))
    for i in range(4):
        write_wav(f"hammer_cold_{i}", synth_hammer_cold(rng, i))
    for i in range(4):
        write_wav(f"tongs_{i}", synth_tongs(rng, i))
    for i in range(4):
        write_wav(f"quench_{i}", synth_quench(rng, i))
    write_wav("loop_quench", synth_loop_quench(rng))
    write_wav("crack", synth_crack(rng))


if __name__ == "__main__":
    main()
