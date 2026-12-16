#!/usr/bin/env python3
"""AETHERIUS - FORJA: Remasterizacao acustica confortavel (estilo ASMR / oficina acolhedora)
e sintese de sons dedicados que faltavam (moldes de pedra/madeira, lingote no bau, polimento suave).

- Faz backup automatico dos WAVs originais em tools/sounds_raw_backup/ (somente na primeira execucao)
- Aplica filtro Butterworth 2-polos + high-shelf quente + limitador soft-knee + normalizacao RMS equilibrada
- Remove aspereza aguda (sibilancia de vapor, rebolo estridente, picos metalicos de martelo que cansam o ouvido)
- Gera sons proprios: mold_pick_0..2, mold_place_0..2, ingot_pick_0..2, loop_polish, polish_done
"""
import math
import os
import random
import shutil
import struct
import wave

HERE = os.path.dirname(os.path.abspath(__file__))
MOD_ROOT = os.path.abspath(os.path.join(HERE, "..", ".."))
SOUNDS_DIR = os.path.join(MOD_ROOT, "Data", "SKSE", "Plugins", "AetheriusForja", "Sounds")
BACKUP_DIR = os.path.join(HERE, "sounds_raw_backup")
SR = 48000


def read_wav(path):
    with wave.open(path, "rb") as w:
        sr = w.getframerate()
        ch = w.getnchannels()
        n = w.getnframes()
        raw = w.readframes(n)
    ints = struct.unpack(f"<{n * ch}h", raw)
    if ch == 1:
        samples = [x / 32768.0 for x in ints]
    else:
        samples = [sum(ints[i * ch + c] for c in range(ch)) / (ch * 32768.0) for i in range(n)]
    return samples, sr


def write_wav(path, samples, sr=SR):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    out = bytearray(len(samples) * 2)
    for i, s in enumerate(samples):
        v = max(-1.0, min(1.0, s))
        struct.pack_into("<h", out, i * 2, int(round(v * 32767.0)))
    with wave.open(path, "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(sr)
        w.writeframes(bytes(out))


def biquad_lowpass(samples, cutoff_hz, q=0.707, sr=SR):
    w0 = 2.0 * math.pi * cutoff_hz / sr
    cw = math.cos(w0)
    sw = math.sin(w0)
    alpha = sw / (2.0 * q)
    b0 = (1.0 - cw) * 0.5
    b1 = 1.0 - cw
    b2 = (1.0 - cw) * 0.5
    a0 = 1.0 + alpha
    a1 = -2.0 * cw
    a2 = 1.0 - alpha
    b0 /= a0; b1 /= a0; b2 /= a0; a1 /= a0; a2 /= a0
    x1 = x2 = y1 = y2 = 0.0
    out = [0.0] * len(samples)
    for i, x0 in enumerate(samples):
        y0 = b0 * x0 + b1 * x1 + b2 * x2 - a1 * y1 - a2 * y2
        out[i] = y0
        x2, x1 = x1, x0
        y2, y1 = y1, y0
    return out


def biquad_highpass(samples, cutoff_hz, q=0.707, sr=SR):
    w0 = 2.0 * math.pi * cutoff_hz / sr
    cw = math.cos(w0)
    sw = math.sin(w0)
    alpha = sw / (2.0 * q)
    b0 = (1.0 + cw) * 0.5
    b1 = -(1.0 + cw)
    b2 = (1.0 + cw) * 0.5
    a0 = 1.0 + alpha
    a1 = -2.0 * cw
    a2 = 1.0 - alpha
    b0 /= a0; b1 /= a0; b2 /= a0; a1 /= a0; a2 /= a0
    x1 = x2 = y1 = y2 = 0.0
    out = [0.0] * len(samples)
    for i, x0 in enumerate(samples):
        y0 = b0 * x0 + b1 * x1 + b2 * x2 - a1 * y1 - a2 * y2
        out[i] = y0
        x2, x1 = x1, x0
        y2, y1 = y1, y0
    return out


def biquad_highshelf(samples, freq_hz, gain_db, sr=SR):
    A = 10.0 ** (gain_db / 40.0)
    w0 = 2.0 * math.pi * freq_hz / sr
    cw = math.cos(w0)
    sw = math.sin(w0)
    alpha = sw / 2.0 * math.sqrt(2.0)
    sqA = math.sqrt(A)
    b0 = A * ((A + 1.0) + (A - 1.0) * cw + 2.0 * sqA * alpha)
    b1 = -2.0 * A * ((A - 1.0) + (A + 1.0) * cw)
    b2 = A * ((A + 1.0) + (A - 1.0) * cw - 2.0 * sqA * alpha)
    a0 = (A + 1.0) - (A - 1.0) * cw + 2.0 * sqA * alpha
    a1 = 2.0 * ((A - 1.0) - (A + 1.0) * cw)
    a2 = (A + 1.0) - (A - 1.0) * cw - 2.0 * sqA * alpha
    b0 /= a0; b1 /= a0; b2 /= a0; a1 /= a0; a2 /= a0
    x1 = x2 = y1 = y2 = 0.0
    out = [0.0] * len(samples)
    for i, x0 in enumerate(samples):
        y0 = b0 * x0 + b1 * x1 + b2 * x2 - a1 * y1 - a2 * y2
        out[i] = y0
        x2, x1 = x1, x0
        y2, y1 = y1, y0
    return out


def remove_dc(samples):
    if not samples:
        return samples
    m = sum(samples) / len(samples)
    return [x - m for x in samples]


def soft_limit_and_level(samples, target_rms, peak_cap, fade_in_ms=4.0, fade_out_ms=14.0, is_loop=False):
    if not samples:
        return samples
    s = remove_dc(samples)
    rms = math.sqrt(sum(x * x for x in s) / len(s))
    if rms < 1e-6:
        return s
    gain = min(3.5, target_rms / rms)
    # Soft-knee tanh limiting so transients feel warm and analog, never piercing or clipped
    k = 1.35 / max(peak_cap, 0.05)
    norm_tanh = math.tanh(1.35)
    out = [peak_cap * math.tanh(x * gain * k) / norm_tanh for x in s]

    if is_loop:
        # Crossfade ends cleanly to guarantee zero loop click after filtering
        fade = min(len(out) // 8, int(0.18 * SR))
        if fade > 64:
            for i in range(fade):
                a = 0.5 - 0.5 * math.cos(math.pi * i / fade)
                out[i] = out[i] * a + out[len(out) - fade + i] * (1.0 - a)
            out = out[: len(out) - fade]
    else:
        fi = min(len(out) // 4, int(fade_in_ms * 0.001 * SR))
        fo = min(len(out) // 3, int(fade_out_ms * 0.001 * SR))
        for i in range(fi):
            out[i] *= (i / max(1, fi))
        for i in range(fo):
            out[len(out) - 1 - i] *= (i / max(1, fo))
    return out


def profile_for(stem):
    """Retorna (lp_hz, shelf_hz, shelf_db, target_rms, peak_cap, is_loop, max_dur_sec)."""
    if stem.startswith("hammer_hot"):
        return (3600, 1900, -5.0, 0.082, 0.50, False, 0.72)
    if stem.startswith("hammer_cold"):
        return (3100, 1700, -5.5, 0.068, 0.44, False, 0.50)
    if stem == "loop_quench":
        return (2650, 1450, -6.5, 0.044, 0.34, True, None)
    if stem.startswith("quench"):
        return (2800, 1500, -6.0, 0.058, 0.40, False, 1.55)
    if stem == "loop_pour":
        return (2350, 1300, -6.0, 0.040, 0.32, True, None)
    if stem.startswith("pour"):
        return (2500, 1400, -5.5, 0.054, 0.38, False, 1.45)
    if stem == "loop_sharpen":
        return (2450, 1350, -7.0, 0.036, 0.28, True, None)
    if stem == "loop_wheel_grind":
        return (2600, 1450, -6.5, 0.040, 0.32, True, None)
    if stem == "loop_wheel_spin":
        return (2100, 1200, -5.0, 0.036, 0.28, True, None)
    if stem == "loop_flame":
        return (2400, 1250, -5.0, 0.040, 0.30, True, None)
    if stem == "loop_smelter":
        return (1750, 950, -5.5, 0.040, 0.30, True, None)
    if stem.startswith("bellows"):
        return (2600, 1400, -4.5, 0.056, 0.38, False, 1.05)
    if stem.startswith("coal"):
        return (2900, 1600, -5.0, 0.050, 0.38, False, 0.65)
    if stem.startswith("shovel_"):
        return (2800, 1550, -5.5, 0.052, 0.40, False, 1.05)
    if stem.startswith("tongs"):
        return (3200, 1800, -5.5, 0.050, 0.38, False, 0.40)
    if stem.startswith("vise_rivet"):
        # Rebite mais enxuto e musical (sem eco longo de 1.55s!)
        return (3100, 1650, -4.5, 0.062, 0.44, False, 0.62)
    if stem.startswith("vise_sharpen"):
        return (2900, 1600, -5.5, 0.052, 0.38, False, 0.95)
    if stem.startswith("vise_leather"):
        return (2700, 1450, -5.0, 0.054, 0.38, False, 0.58)
    if stem.startswith("vise"):
        return (3000, 1650, -5.0, 0.052, 0.38, False, 0.46)
    if stem.startswith("whetstone"):
        return (2700, 1450, -5.5, 0.048, 0.36, False, 0.62)
    if stem == "ignite":
        return (2700, 1400, -4.5, 0.050, 0.38, False, 1.25)
    if stem == "done":
        return (4200, 2400, -2.5, 0.058, 0.40, False, 2.30)
    if stem == "crack":
        return (3100, 1700, -5.0, 0.062, 0.44, False, 0.42)
    if stem == "fizzle":
        return (2400, 1300, -6.5, 0.042, 0.32, False, 1.05)
    if stem.startswith("ui_"):
        return (3800, 2200, -3.0, 0.032, 0.24, False, 0.20)
    return (3200, 1800, -4.5, 0.052, 0.38, False, None)


# --- Novos sons dedicados sintetizados com timbre organico e quente ---

def synth_mold_pick(rng, idx):
    """Molde pesado de pedra/argila deslizando suavemente na prateleira de madeira e sendo erguido."""
    dur = 0.42 + 0.03 * idx
    n = int(dur * SR)
    out = [0.0] * n
    lp1 = lp2 = 0.0
    base_wood = 118.0 + idx * 11.0
    base_stone = 265.0 + idx * 18.0
    for i in range(n):
        t = i / SR
        w = rng.uniform(-1.0, 1.0)
        # Friccao seca e grave de pedra deslizando na madeira (0..0.24s)
        lp1 = lp1 * 0.86 + w * 0.14
        lp2 = lp2 * 0.955 + w * 0.045
        scrape_env = math.sin(min(1.0, t / 0.24) * math.pi) if t < 0.24 else 0.0
        scrape = (lp1 - lp2 * 0.6) * 0.55 * scrape_env
        # Pequeno toque abafado de madeira ao sair da prateleira (0.04s)
        thump = 0.0
        if t > 0.03:
            dt = t - 0.03
            thump = (
                0.42 * math.sin(2.0 * math.pi * base_wood * dt) * math.exp(-dt / 0.048)
                + 0.22 * math.sin(2.0 * math.pi * base_stone * dt) * math.exp(-dt / 0.028)
            )
        # Segundo toque leve quando encaixa na base da bancada (0.20s)
        settle = 0.0
        if t > 0.19:
            dt2 = t - 0.19
            settle = (
                0.55 * math.sin(2.0 * math.pi * (base_wood * 0.84) * dt2) * math.exp(-dt2 / 0.060)
                + 0.28 * math.sin(2.0 * math.pi * (base_stone * 0.92) * dt2) * math.exp(-dt2 / 0.032)
                + lp2 * 0.30 * math.exp(-dt2 / 0.040)
            )
        out[i] = scrape + thump + settle
    out = biquad_lowpass(out, 1450)
    out = biquad_highpass(out, 55)
    return soft_limit_and_level(out, target_rms=0.056, peak_cap=0.38, fade_in_ms=6.0, fade_out_ms=45.0)


def synth_mold_place(rng, idx):
    """Molde pesado de pedra assentando com firmeza na prateleira de madeira (grave, macio e satisfatorio)."""
    dur = 0.36 + 0.02 * idx
    n = int(dur * SR)
    out = [0.0] * n
    lp1 = lp2 = 0.0
    f_wood = 96.0 + idx * 9.0
    f_stone = 225.0 + idx * 16.0
    for i in range(n):
        t = i / SR
        w = rng.uniform(-1.0, 1.0)
        lp1 = lp1 * 0.88 + w * 0.12
        lp2 = lp2 * 0.96 + w * 0.04
        # Impacto grave amortecido de pedra + tampo de madeira
        att = min(1.0, t / 0.005)
        body = (
            0.72 * math.sin(2.0 * math.pi * f_wood * t) * math.exp(-t / 0.058)
            + 0.36 * math.sin(2.0 * math.pi * (f_wood * 1.68) * t) * math.exp(-t / 0.036)
            + 0.24 * math.sin(2.0 * math.pi * f_stone * t) * math.exp(-t / 0.022)
            + (lp1 - lp2 * 0.5) * 0.42 * math.exp(-t / 0.030)
        ) * att
        # Micro-assentamento suave (0.095s)
        settle = 0.0
        if t > 0.095:
            dt = t - 0.095
            settle = 0.26 * math.sin(2.0 * math.pi * (f_wood * 1.12) * dt) * math.exp(-dt / 0.038)
        out[i] = body + settle
    out = biquad_lowpass(out, 1280)
    out = biquad_highpass(out, 50)
    return soft_limit_and_level(out, target_rms=0.058, peak_cap=0.40, fade_in_ms=4.0, fade_out_ms=45.0)


def synth_ingot_pick(rng, idx):
    """Lingote macico de ferro sendo retirado do bau (contato denso e abafado de metal pesado, ZERO som oco/PVC!)."""
    dur = 0.24 + 0.02 * idx
    n = int(dur * SR)
    out = [0.0] * n
    lp1 = lp2 = 0.0
    # Frequencias inarmonicas muito curtas e abafadas (ferro fundido macico nao tem ressonancia oca!)
    f1 = 315.0 + idx * 23.0
    f2 = 547.0 + idx * 31.0
    f3 = 892.0 + idx * 47.0
    f4 = 1365.0 + idx * 53.0
    for i in range(n):
        t = i / SR
        w = rng.uniform(-1.0, 1.0)
        lp1 = lp1 * 0.80 + w * 0.20
        lp2 = lp2 * 0.94 + w * 0.06
        # Friccao seca e curta de ferro pesado arrastando sobre outro lingote (0..0.11s)
        slide_env = math.sin(min(1.0, t / 0.11) * math.pi) if t < 0.11 else 0.0
        slide = (lp1 - lp2 * 0.7) * 0.42 * slide_env
        # Impacto seco e denso de metal solido (decaimento curtissimo ~14..24ms -> pesado, sem sino!)
        att = min(1.0, t / 0.0025)
        clack = (
            0.34 * math.sin(2.0 * math.pi * f1 * t) * math.exp(-t / 0.018)
            + 0.28 * math.sin(2.0 * math.pi * f2 * t) * math.exp(-t / 0.015)
            + 0.22 * math.sin(2.0 * math.pi * f3 * t) * math.exp(-t / 0.012)
            + 0.16 * math.sin(2.0 * math.pi * f4 * t) * math.exp(-t / 0.009)
            + (lp1 - lp2) * 0.55 * math.exp(-t / 0.016)
        ) * att
        # Leve toque amortecido na madeira do bau logo ao erguer (0.045s)
        settle = 0.0
        if t > 0.045:
            dt = t - 0.045
            settle = lp2 * 0.32 * math.exp(-dt / 0.028) + 0.14 * math.sin(2.0 * math.pi * (f2 * 1.13) * dt) * math.exp(-dt / 0.011)
        out[i] = slide + clack + settle
    out = biquad_highpass(out, 110)
    out = biquad_lowpass(out, 2250)
    out = biquad_highshelf(out, 1300, -4.0)
    return soft_limit_and_level(out, target_rms=0.046, peak_cap=0.30, fade_in_ms=2.5, fade_out_ms=32.0)


def synth_ingot_drop(rng, idx):
    """Lingote pesado pousando nas brasas/fornalha: um unico som denso e abafado de ferro entrando nas cinzas/brasas (sem 'plom' oco e sem barulho de carvao solto!)."""
    dur = 0.30 + 0.02 * idx
    n = int(dur * SR)
    out = [0.0] * n
    lp1 = lp2 = 0.0
    f1 = 240.0 + idx * 17.0
    f2 = 438.0 + idx * 29.0
    f3 = 735.0 + idx * 37.0
    for i in range(n):
        t = i / SR
        w = rng.uniform(-1.0, 1.0)
        lp1 = lp1 * 0.78 + w * 0.22
        lp2 = lp2 * 0.945 + w * 0.055
        # Peso abafado do metal macico afundando na cama de cinza/brasa (super curto, ZERO tubo oco!)
        att = min(1.0, t / 0.003)
        thud = (
            0.36 * math.sin(2.0 * math.pi * f1 * t) * math.exp(-t / 0.022)
            + 0.24 * math.sin(2.0 * math.pi * f2 * t) * math.exp(-t / 0.014)
            + 0.14 * math.sin(2.0 * math.pi * f3 * t) * math.exp(-t / 0.010)
            + lp2 * 0.72 * math.exp(-t / 0.032)
        ) * att
        # Micro acomodacao macia na brasa/cinza (ruido quente filtrado suave, 0.01..0.18s)
        ash = (lp1 - lp2 * 0.5) * 0.34 * min(1.0, t / 0.012) * math.exp(-t / 0.068)
        out[i] = thud + ash
    out = biquad_highpass(out, 75)
    out = biquad_lowpass(out, 1750)
    out = biquad_highshelf(out, 950, -5.0)
    return soft_limit_and_level(out, target_rms=0.044, peak_cap=0.28, fade_in_ms=3.0, fade_out_ms=42.0)


def synth_loop_polish(rng):
    """Loop limpo e organico de lixa fina / pedra abrasiva polindo aco (sem som abafado de cobertor nem chiado estridente)."""
    dur = 3.2
    n = int(dur * SR)
    raw = [0.0] * n
    # Base abrasiva fina de lixa no metal (grit fino + leve atrito de vai-e-vem + micro-ressonancia metalica sutil)
    prev_w = 0.0
    hp_state = 0.0
    for i in range(n):
        t = i / SR
        w = rng.uniform(-1.0, 1.0)
        # Diferenca de primeira ordem realca textura granular de lixa sem graves abafados
        grit = (w - 0.72 * prev_w)
        prev_w = w
        # Micro-graos irregulares da lixa correndo sobre a carepa do metal
        grain_mod = 0.78 + 0.22 * math.sin(2.0 * math.pi * 23.0 * t + 1.5 * math.sin(2.0 * math.pi * 5.0 * t))
        # Passada natural de ida e volta (~1.875 ciclos/s = 6 ciclos exatos em 3.2s para loop perfeito!)
        phase = 2.0 * math.pi * 1.875 * t
        fwd = max(0.0, math.sin(phase))
        back = max(0.0, -math.sin(phase))
        stroke = 0.34 + 0.66 * (fwd ** 0.75 + 0.78 * (back ** 0.85))
        # Filtro leve no grit + micro-brilho metalico muito discreto da lamina/chapa vibrando sob a lixa
        hp_state = 0.62 * hp_state + 0.38 * grit
        abrasive = (grit - 0.55 * hp_state) * grain_mod * stroke
        metal_sheen = (
            0.018 * math.sin(2.0 * math.pi * 2180.0 * t + 0.9 * grit)
            + 0.011 * math.sin(2.0 * math.pi * 3340.0 * t + 1.2 * grit)
        ) * stroke
        raw[i] = abrasive + metal_sheen
    # Passa-banda limpa de lixa fina em metal (1250 Hz .. 4600 Hz): zero som de "cobertor" e zero apito estridente!
    raw = biquad_highpass(raw, 1250)
    raw = biquad_lowpass(raw, 4600)
    raw = biquad_highshelf(raw, 3100, -3.5)
    return soft_limit_and_level(raw, target_rms=0.032, peak_cap=0.22, is_loop=True)


def synth_polish_done():
    """Brilho sutil e gratificante de aco polido finalizado (harmonico suave, sem agudo estridente)."""
    dur = 0.85
    n = int(dur * SR)
    out = [0.0] * n
    # Acorde harmonico quente e limpo (Re5 -> La5 -> Re6 suave)
    freqs = [(587.33, 0.42, 0.24, 0.00), (880.00, 0.34, 0.26, 0.055), (1174.66, 0.24, 0.30, 0.115)]
    for i in range(n):
        t = i / SR
        v = 0.0
        for f, amp, dec, delay in freqs:
            if t >= delay:
                dt = t - delay
                env = min(1.0, dt / 0.018) * math.exp(-dt / dec)
                v += amp * (math.sin(2.0 * math.pi * f * dt) + 0.18 * math.sin(2.0 * math.pi * f * 2.0 * dt)) * env
        out[i] = v
    out = biquad_lowpass(out, 3200)
    return soft_limit_and_level(out, target_rms=0.050, peak_cap=0.34, fade_in_ms=8.0, fade_out_ms=80.0)


def main():
    os.makedirs(BACKUP_DIR, exist_ok=True)
    # 1. Backup dos originais (se ainda nao existir)
    for fn in sorted(os.listdir(SOUNDS_DIR)):
        if not fn.endswith(".wav"):
            continue
        src = os.path.join(SOUNDS_DIR, fn)
        bak = os.path.join(BACKUP_DIR, fn)
        # Nao faz backup de sons gerados novos se reexecutar
        stem = os.path.splitext(fn)[0]
        if stem.startswith(("mold_pick_", "mold_place_", "ingot_pick_", "ingot_drop_")) or stem in ("loop_polish", "polish_done"):
            continue
        if not os.path.exists(bak):
            shutil.copy2(src, bak)

    # 2. Remasterizar todos os WAVs originais com timbre quente, uniforme e sem fadiga
    count = 0
    for fn in sorted(os.listdir(BACKUP_DIR)):
        if not fn.endswith(".wav"):
            continue
        stem = os.path.splitext(fn)[0]
        samples, sr = read_wav(os.path.join(BACKUP_DIR, fn))
        lp_hz, sh_hz, sh_db, t_rms, p_cap, is_loop, max_dur = profile_for(stem)
        if max_dur is not None and len(samples) > int(max_dur * sr):
            cut = int(max_dur * sr)
            tail = min(cut // 3, int(0.14 * sr))
            samples = samples[:cut]
            for i in range(tail):
                samples[cut - 1 - i] *= (i / max(1, tail))
        s = remove_dc(samples)
        s = biquad_highpass(s, 45.0, sr=sr)
        s = biquad_lowpass(s, lp_hz, q=0.707, sr=sr)
        s = biquad_highshelf(s, sh_hz, sh_db, sr=sr)
        s = soft_limit_and_level(s, target_rms=t_rms, peak_cap=p_cap, is_loop=is_loop)
        write_wav(os.path.join(SOUNDS_DIR, fn), s, sr=sr)
        count += 1

    # 3. Gerar novos sons dedicados (moldes, lingotes macicos no bau/fornalha, polimento!)
    rng = random.Random(20261214)
    for i in range(3):
        write_wav(os.path.join(SOUNDS_DIR, f"mold_pick_{i}.wav"), synth_mold_pick(rng, i))
        write_wav(os.path.join(SOUNDS_DIR, f"mold_place_{i}.wav"), synth_mold_place(rng, i))
        write_wav(os.path.join(SOUNDS_DIR, f"ingot_pick_{i}.wav"), synth_ingot_pick(rng, i))
        write_wav(os.path.join(SOUNDS_DIR, f"ingot_drop_{i}.wav"), synth_ingot_drop(rng, i))
    write_wav(os.path.join(SOUNDS_DIR, "loop_polish.wav"), synth_loop_polish(rng))
    # Remove polish_done.wav se existir (sem som 'Plimm' ao concluir polimento)
    pd_path = os.path.join(SOUNDS_DIR, "polish_done.wav")
    if os.path.exists(pd_path):
        os.remove(pd_path)

    print(f"Remasterizados {count} WAVs originais + 13 novos sons dedicados em {SOUNDS_DIR}")


if __name__ == "__main__":
    main()
