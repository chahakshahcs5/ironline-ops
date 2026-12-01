#!/usr/bin/env python3
"""
Generates rich, multi-layered procedural WAV SFX assets in assets/audio/ using Python stdlib.
Uses biquad resonant filtering, early-reflection convolution reverb, transient shaping,
and multi-stage mechanical foley for production-grade combat, weapon, movement, and ambient audio.
"""

import math
import random
import struct
import wave
from pathlib import Path

SR = 44100


def write_wav(path: Path, samples, sample_rate: int = SR):
    path.parent.mkdir(parents=True, exist_ok=True)
    peak = max((abs(s) for s in samples), default=1.0)
    scale = 0.95 / peak if peak > 0.95 else 1.0
    with wave.open(str(path), "wb") as wf:
        wf.setnchannels(1)
        wf.setsampwidth(2)
        wf.setframerate(sample_rate)
        pcm = bytearray()
        for s in samples:
            v = max(-1.0, min(1.0, s * scale))
            pcm.extend(struct.pack("<h", int(v * 32767.0)))
        wf.writeframes(bytes(pcm))


def soft_clip(x: float, drive: float = 1.6) -> float:
    return math.tanh(x * drive) / drive


def biquad_filter(samples, mode: str, freq: float, q: float = 0.707, sr: int = SR):
    w0 = 2.0 * math.pi * max(20.0, min(freq, sr * 0.45)) / sr
    cos_w0 = math.cos(w0)
    sin_w0 = math.sin(w0)
    alpha = sin_w0 / (2.0 * max(0.1, q))
    a0 = 1.0 + alpha
    if mode == "lp":
        b0 = (1.0 - cos_w0) * 0.5
        b1 = 1.0 - cos_w0
        b2 = (1.0 - cos_w0) * 0.5
    elif mode == "hp":
        b0 = (1.0 + cos_w0) * 0.5
        b1 = -(1.0 + cos_w0)
        b2 = (1.0 + cos_w0) * 0.5
    else:  # bp
        b0 = alpha
        b1 = 0.0
        b2 = -alpha
    a1 = -2.0 * cos_w0
    a2 = 1.0 - alpha
    b0 /= a0
    b1 /= a0
    b2 /= a0
    a1 /= a0
    a2 /= a0

    x1 = x2 = y1 = y2 = 0.0
    out = [0.0] * len(samples)
    for i, x in enumerate(samples):
        y = b0 * x + b1 * x1 + b2 * x2 - a1 * y1 - a2 * y2
        x2, x1 = x1, x
        y2, y1 = y1, y
        out[i] = y
    return out


def add_room_tail(samples, wet: float = 0.28, decay: float = 4.5, sr: int = SR):
    """Multi-tap Schroeder-style early reflections + diffused outdoor/courtyard tail."""
    taps_ms = [17, 29, 43, 61, 89, 127, 173, 229, 293]
    out = list(samples)
    extra = int(0.35 * sr)
    out.extend([0.0] * extra)
    for idx, ms in enumerate(taps_ms):
        d = int(ms * 0.001 * sr)
        g = wet * math.exp(-(ms * 0.001) * decay) * (0.72 if idx % 2 == 0 else 0.54)
        for i in range(len(samples)):
            out[i + d] += samples[i] * g
    # Low-pass the wet tail slightly for natural air absorption
    tail = biquad_filter(out, "lp", 3600.0, 0.7, sr)
    return [soft_clip(out[i] * 0.80 + tail[i] * 0.25, 1.3) for i in range(len(out))]


def gen_gunshot(
    duration: float,
    punch_freq: float,
    crack_freq: float,
    tail_decay: float,
    mech_delay_s: float = 0.028,
    seed: int = 42,
    sr: int = SR,
):
    rng = random.Random(seed)
    n = int(duration * sr)
    noise_raw = [rng.random() * 2.0 - 1.0 for _ in range(n)]
    crack_bp = biquad_filter(noise_raw, "bp", crack_freq, 1.1, sr)
    body_lp = biquad_filter(noise_raw, "lp", 950.0, 0.85, sr)

    out = [0.0] * n
    phase_sub = 0.0
    phase_punch = 0.0
    for i in range(n):
        t = i / sr
        # 1. Supersonic muzzle shockwave transient (0..6ms)
        shock = math.exp(-t * 320.0) * (noise_raw[i] * 0.65 + crack_bp[i] * 0.75)
        # 2. High-pressure gas blast envelope
        blast = crack_bp[i] * math.exp(-t * (tail_decay * 1.65)) * 0.85
        # 3. Chamber low-end chest thump (swept sine + filtered noise)
        f_p = punch_freq * (0.35 + 1.65 * math.exp(-t * 48.0))
        phase_punch += 2.0 * math.pi * f_p / sr
        punch = math.sin(phase_punch) * math.exp(-t * 32.0) * 0.95

        f_sub = punch_freq * 0.42
        phase_sub += 2.0 * math.pi * f_sub / sr
        sub = math.sin(phase_sub) * math.exp(-t * 19.0) * 0.55

        # 4. Crisp bolt/carrier mechanical clack
        mech = 0.0
        if t >= mech_delay_s:
            tm = t - mech_delay_s
            mech = (math.sin(2.0 * math.pi * 2400.0 * tm) * 0.45 + crack_bp[i] * 0.55) * math.exp(-tm * 115.0) * 0.34

        # 5. Resonant air rumble tail
        rumble = body_lp[i] * math.exp(-t * tail_decay) * 0.65
        out[i] = soft_clip(shock * 1.15 + blast + punch + sub + rumble + mech, 1.85)
    return add_room_tail(out, wet=0.32, decay=4.2, sr=sr)


def gen_silenced_shot(sr: int = SR):
    rng = random.Random(101)
    n = int(0.18 * sr)
    noise = [rng.random() * 2.0 - 1.0 for _ in range(n)]
    puff_bp = biquad_filter(noise, "bp", 1650.0, 1.2, sr)
    thump_lp = biquad_filter(noise, "lp", 520.0, 0.9, sr)
    out = [0.0] * n
    for i in range(n):
        t = i / sr
        pneumatic = puff_bp[i] * math.exp(-t * 44.0) * 0.85
        sub = math.sin(2.0 * math.pi * 175.0 * math.exp(-t * 28.0) * t) * math.exp(-t * 46.0) * 0.70
        bolt = (math.sin(2.0 * math.pi * 2850.0 * max(0.0, t - 0.012)) * 0.5 + thump_lp[i] * 0.5) * math.exp(-max(0.0, t - 0.012) * 110.0) * 0.42
        out[i] = soft_clip(pneumatic + sub + bolt, 1.5)
    return out


def gen_explosion(sr: int = SR):
    rng = random.Random(48)
    n = int(1.35 * sr)
    noise = [rng.random() * 2.0 - 1.0 for _ in range(n)]
    sub_lp = biquad_filter(noise, "lp", 180.0, 0.75, sr)
    mid_bp = biquad_filter(noise, "bp", 680.0, 0.9, sr)
    crackle_hp = biquad_filter(noise, "hp", 2800.0, 0.7, sr)
    out = [0.0] * n
    phase = 0.0
    for i in range(n):
        t = i / sr
        f = 82.0 * math.exp(-t * 7.5) + 26.0
        phase += 2.0 * math.pi * f / sr
        boom = math.sin(phase) * math.exp(-t * 4.8) * 1.15
        shock = math.exp(-t * 140.0) * noise[i] * 1.10
        fire = (sub_lp[i] * 1.35 + mid_bp[i] * 0.85) * math.exp(-t * 3.4)
        debris = crackle_hp[i] * math.exp(-max(0.0, t - 0.08) * 5.2) * (0.45 if (i % 7 < 2) else 0.14)
        out[i] = soft_clip(boom + shock + fire + debris, 1.9)
    return add_room_tail(out, wet=0.38, decay=2.8, sr=sr)


def gen_reload(duration: float = 1.45, sr: int = SR):
    """Multi-stage tactical firearm reload: mag catch click -> mag slide out -> mag insert slap -> bolt rack."""
    rng = random.Random(13)
    n = int(duration * sr)
    noise = [rng.random() * 2.0 - 1.0 for _ in range(n)]
    metal_bp = biquad_filter(noise, "bp", 2800.0, 2.2, sr)
    scrape_bp = biquad_filter(noise, "bp", 1250.0, 1.8, sr)
    thud_lp = biquad_filter(noise, "lp", 420.0, 1.0, sr)
    out = [0.0] * n

    def add_clack(t0: float, freq: float, decay: float, amp: float, scrape_w: float = 0.4):
        s0 = int(t0 * sr)
        for k in range(int(0.14 * sr)):
            idx = s0 + k
            if idx >= n:
                break
            tk = k / sr
            tone = (math.sin(2.0 * math.pi * freq * tk) + 0.45 * math.sin(2.0 * math.pi * freq * 1.62 * tk)) * math.exp(-tk * decay)
            fric = (metal_bp[idx] * scrape_w + thud_lp[idx] * (1.0 - scrape_w)) * math.exp(-tk * (decay * 0.7))
            out[idx] += (tone * 0.65 + fric * 0.65) * amp

    # Stage 1: Mag release button + polymer/steel slide-out
    add_clack(0.04, 1950.0, 75.0, 0.55, 0.7)
    add_clack(0.18, 920.0, 28.0, 0.45, 0.8)
    # Stage 2: Fresh mag seated + firm palm slap
    add_clack(0.72, 620.0, 38.0, 0.78, 0.3)
    add_clack(0.84, 1480.0, 62.0, 0.65, 0.6)
    # Stage 3: Charging handle pull back + forward snap
    add_clack(1.12, 2350.0, 52.0, 0.65, 0.85)
    add_clack(1.25, 2950.0, 68.0, 0.82, 0.75)

    for i in range(n):
        out[i] = soft_clip(out[i] + scrape_bp[i] * 0.04 * math.exp(-abs((i / sr) - 0.75) * 3.0), 1.4)
    return out


def gen_footstep(surface: str = "concrete", sr: int = SR):
    rng = random.Random(7 + hash(surface) % 100)
    n = int(0.15 * sr)
    noise = [rng.random() * 2.0 - 1.0 for _ in range(n)]
    out = [0.0] * n
    if surface == "metal":
        bp = biquad_filter(noise, "bp", 1650.0, 2.5, sr)
        for i in range(n):
            t = i / sr
            clang = (math.sin(2.0 * math.pi * 410.0 * t) * 0.45 + math.sin(2.0 * math.pi * 890.0 * t) * 0.30) * math.exp(-t * 28.0)
            scuff = bp[i] * math.exp(-t * 45.0) * 0.55
            out[i] = soft_clip(clang + scuff, 1.3)
    elif surface == "sand":
        bp = biquad_filter(noise, "bp", 1850.0, 0.8, sr)
        for i in range(n):
            t = i / sr
            crunch = bp[i] * math.exp(-t * 26.0) * (0.75 + 0.25 * math.sin(t * 140.0))
            thud = math.sin(2.0 * math.pi * 76.0 * t) * math.exp(-t * 42.0) * 0.42
            out[i] = soft_clip(crunch + thud, 1.3)
    else:
        lp = biquad_filter(noise, "lp", 540.0, 0.9, sr)
        hp = biquad_filter(noise, "bp", 2200.0, 1.2, sr)
        for i in range(n):
            t = i / sr
            heel = math.sin(2.0 * math.pi * (95.0 * math.exp(-t * 18.0) + 48.0) * t) * math.exp(-t * 36.0) * 0.78
            grit = (lp[i] * 0.45 + hp[i] * 0.35) * math.exp(-t * 42.0)
            gear = hp[i] * math.exp(-max(0.0, t - 0.045) * 55.0) * 0.16 if t > 0.045 else 0.0
            out[i] = soft_clip(heel + grit + gear, 1.4)
    return out


def gen_bullet_whiz(sr: int = SR):
    rng = random.Random(401)
    n = int(0.20 * sr)
    noise = [rng.random() * 2.0 - 1.0 for _ in range(n)]
    bp = biquad_filter(noise, "bp", 2100.0, 1.1, sr)
    out = [0.0] * n
    phase = 0.0
    for i in range(n):
        t = i / sr
        crack = math.exp(-((t - 0.022) / 0.0032) ** 2) * noise[i] * 1.15
        freq = 3200.0 * math.exp(-t * 15.0) + 380.0
        phase += 2.0 * math.pi * freq / sr
        whine = math.sin(phase) * math.exp(-((t - 0.045) / 0.042) ** 2) * 0.42
        air = bp[i] * math.exp(-((t - 0.042) / 0.036) ** 2) * 0.55
        out[i] = soft_clip(crack + whine + air, 1.5)
    return out


def gen_impact_concrete(sr: int = SR):
    rng = random.Random(402)
    n = int(0.26 * sr)
    noise = [rng.random() * 2.0 - 1.0 for _ in range(n)]
    bp = biquad_filter(noise, "bp", 1500.0, 1.0, sr)
    out = [0.0] * n
    for i in range(n):
        t = i / sr
        crack = math.exp(-t * 150.0) * noise[i] * 0.90
        thud = math.sin(2.0 * math.pi * 108.0 * t) * math.exp(-t * 46.0) * 0.58
        g1 = math.exp(-((t - 0.055) / 0.011) ** 2) * bp[i] * 0.42
        g2 = math.exp(-((t - 0.115) / 0.014) ** 2) * bp[i] * 0.28
        out[i] = soft_clip(crack + thud + g1 + g2, 1.4)
    return out


def gen_impact_metal(sr: int = SR):
    rng = random.Random(403)
    n = int(0.28 * sr)
    noise = [rng.random() * 2.0 - 1.0 for _ in range(n)]
    out = [0.0] * n
    for i in range(n):
        t = i / sr
        ping = (
            math.sin(2.0 * math.pi * 2240.0 * t) * 0.48 +
            math.sin(2.0 * math.pi * 3560.0 * t) * 0.34 +
            math.sin(2.0 * math.pi * 5240.0 * t) * 0.20
        ) * math.exp(-t * 20.0)
        snap = noise[i] * math.exp(-t * 140.0) * 0.65
        out[i] = soft_clip(ping + snap, 1.5)
    return out


def gen_impact_flesh(sr: int = SR):
    rng = random.Random(404)
    n = int(0.15 * sr)
    noise = [rng.random() * 2.0 - 1.0 for _ in range(n)]
    lp = biquad_filter(noise, "lp", 480.0, 0.9, sr)
    out = [0.0] * n
    for i in range(n):
        t = i / sr
        thud = math.sin(2.0 * math.pi * (105.0 * math.exp(-t * 20.0) + 45.0) * t) * math.exp(-t * 36.0)
        out[i] = soft_clip(thud * 0.85 + lp[i] * math.exp(-t * 42.0) * 0.72, 1.4)
    return out


def gen_grenade_bounce(sr: int = SR):
    n = int(0.16 * sr)
    out = [0.0] * n
    for i in range(n):
        t = i / sr
        clink = (math.sin(2.0 * math.pi * 1480.0 * t) + 0.55 * math.sin(2.0 * math.pi * 2760.0 * t)) * math.exp(-t * 40.0)
        thud = math.sin(2.0 * math.pi * 155.0 * t) * math.exp(-t * 48.0)
        out[i] = soft_clip(clink * 0.58 + thud * 0.52, 1.3)
    return out


def gen_tone_ping(freq1: float, freq2: float, duration: float, decay: float = 28.0, sr: int = SR):
    n = int(duration * sr)
    return [(0.55 * math.sin(2.0 * math.pi * freq1 * (i / sr)) + 0.45 * math.sin(2.0 * math.pi * freq2 * (i / sr))) * math.exp(-(i / sr) * decay) * 0.70 for i in range(n)]


def gen_noise_sweep(duration: float, decay: float, f0: float, f1: float, seed: int, sr: int = SR):
    rng = random.Random(seed)
    n = int(duration * sr)
    noise = [rng.random() * 2.0 - 1.0 for _ in range(n)]
    bp = biquad_filter(noise, "bp", (f0 + f1) * 0.5, 0.9, sr)
    out = [0.0] * n
    phase = 0.0
    for i in range(n):
        t = i / sr
        env = math.exp(-t * decay)
        freq = f0 + (f1 - f0) * (t / duration)
        phase += 2.0 * math.pi * freq / sr
        out[i] = soft_clip((math.sin(phase) * 0.35 + bp[i] * 0.65) * env, 1.3) * 0.78
    return out


def gen_chime_chord(freqs, duration: float, decay: float, sr: int = SR):
    n = int(duration * sr)
    out = [0.0] * n
    for i in range(n):
        t = i / sr
        env = min(1.0, t * 80.0) * math.exp(-t * decay)
        s = sum(math.sin(2.0 * math.pi * f * t) for f in freqs) / max(1, len(freqs))
        out[i] = s * env * 0.72
    return out


def gen_shell_clink(sr: int = SR):
    n = int(0.18 * sr)
    out = [0.0] * n
    for i in range(n):
        t = i / sr
        b1 = (math.sin(2.0 * math.pi * 4180.0 * t) + 0.6 * math.sin(2.0 * math.pi * 6420.0 * t)) * math.exp(-t * 58.0)
        b2 = (math.sin(2.0 * math.pi * 4320.0 * max(0.0, t - 0.055)) * math.exp(-max(0.0, t - 0.055) * 70.0)) * 0.48 if t > 0.055 else 0.0
        b3 = (math.sin(2.0 * math.pi * 4490.0 * max(0.0, t - 0.095)) * math.exp(-max(0.0, t - 0.095) * 85.0)) * 0.26 if t > 0.095 else 0.0
        out[i] = (b1 + b2 + b3) * 0.42
    return out


def gen_ricochet(sr: int = SR):
    rng = random.Random(205)
    n = int(0.28 * sr)
    out = [0.0] * n
    phase = 0.0
    for i in range(n):
        t = i / sr
        freq = 3900.0 * math.exp(-t * 9.5) + 680.0
        phase += 2.0 * math.pi * freq / sr
        whine = math.sin(phase) * math.exp(-t * 12.5)
        spark = (rng.random() * 2.0 - 1.0) * math.exp(-t * 68.0) * 0.40
        out[i] = soft_clip(whine * 0.62 + spark, 1.4) * 0.75
    return out


def gen_bomb_beep(sr: int = SR):
    n = int(0.11 * sr)
    return [(math.sin(2.0 * math.pi * 2450.0 * (i / sr)) + 0.35 * math.sin(2.0 * math.pi * 4900.0 * (i / sr))) * (math.exp(-(i / sr) * 32.0) if (i / sr) < 0.08 else 0.0) * 0.58 for i in range(n)]


def gen_uav_ping(sr: int = SR):
    n = int(0.45 * sr)
    out = [0.0] * n
    for i in range(n):
        t = i / sr
        p1 = math.sin(2.0 * math.pi * 1320.0 * t) * math.exp(-t * 8.5)
        p2 = math.sin(2.0 * math.pi * 1980.0 * max(0.0, t - 0.14)) * math.exp(-max(0.0, t - 0.14) * 9.5) if t > 0.14 else 0.0
        out[i] = (p1 + p2) * 0.55
    return out


def gen_heartbeat(sr: int = SR):
    n = int(0.45 * sr)
    out = [0.0] * n
    for i in range(n):
        t = i / sr
        b1 = math.sin(2.0 * math.pi * 56.0 * t) * math.exp(-t * 22.0)
        b2 = math.sin(2.0 * math.pi * 50.0 * max(0.0, t - 0.18)) * math.exp(-max(0.0, t - 0.18) * 24.0) if t > 0.18 else 0.0
        out[i] = (b1 * 0.85 + b2 * 0.65) * 0.80
    return out


def gen_wave_horn(sr: int = SR):
    n = int(0.75 * sr)
    out = [0.0] * n
    for i in range(n):
        t = i / sr
        env = min(1.0, t * 14.0) * math.exp(-max(0.0, t - 0.18) * 4.2)
        s = (
            math.sin(2.0 * math.pi * 146.83 * t) * 0.50 +
            math.sin(2.0 * math.pi * 220.0 * t) * 0.35 +
            math.sin(2.0 * math.pi * 293.66 * t) * 0.25
        )
        out[i] = soft_clip(s, 1.5) * env * 0.72
    return out


def gen_ambient_wind_loop(sr: int = SR):
    """Seamless 6.0-second crossfaded outdoor wind + distant urban air bed for looping."""
    rng = random.Random(333)
    dur = 6.0
    n = int(dur * sr)
    xfade = int(0.5 * sr)
    raw = [rng.random() * 2.0 - 1.0 for _ in range(n + xfade)]
    lp = biquad_filter(raw, "lp", 340.0, 0.707, sr)
    air = biquad_filter(raw, "bp", 720.0, 0.9, sr)
    buf = [0.0] * (n + xfade)
    for i in range(n + xfade):
        t = i / sr
        swell = 0.65 + 0.35 * math.sin(2.0 * math.pi * (t / dur))
        buf[i] = (lp[i] * 0.55 + air[i] * 0.22) * swell * 0.38
    out = buf[:n]
    for i in range(xfade):
        a = i / xfade
        out[i] = buf[i] * a + buf[n + i] * (1.0 - a)
    return out


def main():
    audio_dir = Path(__file__).resolve().parents[2] / "assets" / "audio"
    write_wav(audio_dir / "shot_rifle.wav", gen_gunshot(0.42, 162.0, 1950.0, 14.0, 0.026, 42))
    write_wav(audio_dir / "shot_smg.wav", gen_gunshot(0.28, 228.0, 2400.0, 20.0, 0.018, 43))
    write_wav(audio_dir / "shot_lmg.wav", gen_gunshot(0.48, 134.0, 1750.0, 11.5, 0.032, 44))
    write_wav(audio_dir / "shot_pistol.wav", gen_gunshot(0.30, 195.0, 2100.0, 18.0, 0.020, 45))
    write_wav(audio_dir / "shot_shotgun.wav", gen_gunshot(0.55, 96.0, 1450.0, 9.0, 0.045, 46))
    write_wav(audio_dir / "shot_sniper.wav", gen_gunshot(0.65, 112.0, 2350.0, 7.2, 0.055, 47))
    write_wav(audio_dir / "shot_silenced.wav", gen_silenced_shot())
    write_wav(audio_dir / "explosion.wav", gen_explosion())

    write_wav(audio_dir / "footstep.wav", gen_footstep("concrete"))
    write_wav(audio_dir / "footstep_metal.wav", gen_footstep("metal"))
    write_wav(audio_dir / "footstep_sand.wav", gen_footstep("sand"))

    write_wav(audio_dir / "reload.wav", gen_reload(1.45))
    write_wav(audio_dir / "hitmarker.wav", gen_tone_ping(1640.0, 2460.0, 0.085, 36.0))
    write_wav(audio_dir / "headshot.wav", gen_chime_chord([2093.0, 2793.8, 3951.1], 0.19, 18.0))
    write_wav(audio_dir / "armor_hit.wav", gen_tone_ping(560.0, 1320.0, 0.11, 26.0))
    write_wav(audio_dir / "armor_break.wav", gen_noise_sweep(0.32, 10.5, 1950.0, 320.0, 19))
    write_wav(audio_dir / "melee_slash.wav", gen_noise_sweep(0.18, 20.0, 1180.0, 290.0, 31))
    write_wav(audio_dir / "pin_pull.wav", gen_chime_chord([2500.0, 3350.0], 0.11, 30.0))
    write_wav(audio_dir / "smoke_hiss.wav", gen_noise_sweep(0.95, 2.4, 520.0, 210.0, 55))
    write_wav(audio_dir / "flashbang.wav", gen_noise_sweep(0.85, 4.4, 3600.0, 3250.0, 77))
    write_wav(audio_dir / "incendiary.wav", gen_noise_sweep(0.75, 3.4, 320.0, 760.0, 91))
    write_wav(audio_dir / "pickup.wav", gen_chime_chord([660.0, 990.0], 0.18, 17.0))
    write_wav(audio_dir / "buy_purchase.wav", gen_chime_chord([880.0, 1320.0, 1760.0], 0.20, 15.0))
    write_wav(audio_dir / "dry_fire.wav", gen_tone_ping(1120.0, 480.0, 0.055, 45.0))
    write_wav(audio_dir / "shell_clink.wav", gen_shell_clink())
    write_wav(audio_dir / "ricochet.wav", gen_ricochet())
    write_wav(audio_dir / "bomb_beep.wav", gen_bomb_beep())
    write_wav(audio_dir / "bomb_planted.wav", gen_chime_chord([740.0, 1108.7, 1480.0], 0.38, 8.5))
    write_wav(audio_dir / "bomb_defused.wav", gen_chime_chord([523.25, 659.25, 783.99, 1046.5], 0.45, 7.0))
    write_wav(audio_dir / "uav_ping.wav", gen_uav_ping())
    write_wav(audio_dir / "killstreak_ready.wav", gen_chime_chord([587.33, 880.0, 1174.66], 0.36, 8.0))
    write_wav(audio_dir / "slide_whoosh.wav", gen_noise_sweep(0.32, 8.0, 520.0, 170.0, 112))
    write_wav(audio_dir / "jump_effort.wav", gen_noise_sweep(0.12, 24.0, 220.0, 420.0, 118))
    write_wav(audio_dir / "land_thud.wav", gen_gunshot(0.16, 78.0, 420.0, 24.0, 0.08, 121))
    write_wav(audio_dir / "heartbeat_low.wav", gen_heartbeat())
    write_wav(audio_dir / "ping_marker.wav", gen_tone_ping(1046.5, 1567.98, 0.15, 22.0))
    write_wav(audio_dir / "wave_start.wav", gen_wave_horn())
    write_wav(audio_dir / "ambient_wind.wav", gen_ambient_wind_loop())
    write_wav(audio_dir / "bullet_whiz.wav", gen_bullet_whiz())
    write_wav(audio_dir / "impact_concrete.wav", gen_impact_concrete())
    write_wav(audio_dir / "impact_metal.wav", gen_impact_metal())
    write_wav(audio_dir / "impact_flesh.wav", gen_impact_flesh())
    write_wav(audio_dir / "grenade_bounce.wav", gen_grenade_bounce())
    print(f"Generated 43 studio-layered WAV SFX files in {audio_dir}")


if __name__ == "__main__":
    main()
