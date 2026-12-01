#!/usr/bin/env python3
"""
High-Realism CC0 Ballistic & Impact Audio Pipeline.

Downloads verified CC0-1.0 multi-mic firearm recordings (FreeFirearmsSFXLibrary Master
Tracks: behind-shooter, near, mid, far distance + suppressed .300 Blackout & Walther PPQ),
Deases/GunLib CC0-1.0 heavy ordnance, Open Game SFX Index CC0-1.0 impacts/hits, and
Archive.org SSE_Library_BULLETS CC0-1.0 metal/ricochet slices.

Produces onset-aligned (<1.5ms), multi-mic mastered, round-robin variant WAVs (44.1 kHz,
16-bit mono) for every weapon class, distance tail, supersonic/subsonic bullet whiz,
material-specific bullet impact (concrete/wood/sand/metal/flesh), armor hit/break,
ricochet, headshot, hitmarker, and brass shell clinks.
"""

from __future__ import annotations

import array
import concurrent.futures
import math
import os
import random
import shutil
import struct
import subprocess
import tempfile
import urllib.parse
import urllib.request
import wave
from pathlib import Path

SR = 44100
ROOT = Path(__file__).resolve().parents[2]
AUD_OUT = ROOT / "assets" / "audio"
CACHE = Path(os.environ.get("IRONLINE_ASSET_CACHE") or (Path(tempfile.gettempdir()) / "ironline_asset_cache" / "ballistic_upgrade"))
HEADERS = {"User-Agent": "IronlineOpsBallisticAudio/2.0"}

FFSFX = "https://raw.githubusercontent.com/buddingmonkey/FreeFirearmsSFXLibrary/main/Master%20Tracks"
SFX_IDX = "https://raw.githubusercontent.com/Mcamento8/open-game-sfx-index/main/audio"
GUNLIB = "https://raw.githubusercontent.com/Deases/GunLib/main/sounds"
SSE_BUL = "https://archive.org/download/SSE_Library_BULLETS"

# Strictly CC0-1.0 / Public Domain downloads
SOURCES: dict[str, str] = {
    # AR-15 (5.56x45)
    "ar_behind_1.wav": f"{FFSFX}/AR-15/D_27.wav",
    "ar_behind_2.wav": f"{FFSFX}/AR-15/D_29.wav",
    "ar_near_1.wav": f"{FFSFX}/AR-15/D_31.wav",
    "ar_near_2.wav": f"{FFSFX}/AR-15/D_32.wav",
    "ar_mid_1.wav": f"{FFSFX}/AR-15/D_23.wav",
    "ar_mid_2.wav": f"{FFSFX}/AR-15/D_24.wav",
    "ar_far_1.wav": f"{FFSFX}/AR-15/D_25.wav",
    "ar_far_2.wav": f"{FFSFX}/AR-15/D_26.wav",
    # AK-47 (7.62x39)
    "ak_behind_1.wav": f"{FFSFX}/AK-47/C_39.wav",
    "ak_behind_2.wav": f"{FFSFX}/AK-47/C_42.wav",
    "ak_near_1.wav": f"{FFSFX}/AK-47/C_25.wav",
    "ak_near_2.wav": f"{FFSFX}/AK-47/C_28.wav",
    "ak_mid_1.wav": f"{FFSFX}/AK-47/C_31.wav",
    "ak_mid_2.wav": f"{FFSFX}/AK-47/C_37.wav",
    "ak_far_1.wav": f"{FFSFX}/AK-47/C_17.wav",
    "ak_far_2.wav": f"{FFSFX}/AK-47/C_23.wav",
    # Carl Gustav M45 (9mm SMG) & PPSh (7.62x25 SMG)
    "m45_behind_1.wav": f"{FFSFX}/Carl%20Gustav%20M45_Swedish%20K/G_26.wav",
    "m45_behind_2.wav": f"{FFSFX}/Carl%20Gustav%20M45_Swedish%20K/G_32.wav",
    "m45_near_1.wav": f"{FFSFX}/Carl%20Gustav%20M45_Swedish%20K/G_25.wav",
    "m45_near_2.wav": f"{FFSFX}/Carl%20Gustav%20M45_Swedish%20K/G_31.wav",
    "m45_mid_1.wav": f"{FFSFX}/Carl%20Gustav%20M45_Swedish%20K/G_14.wav",
    "m45_far_1.wav": f"{FFSFX}/Carl%20Gustav%20M45_Swedish%20K/G_13.wav",
    "ppsh_behind_1.wav": f"{FFSFX}/PPSh/P_25.wav",
    "ppsh_near_1.wav": f"{FFSFX}/PPSh/P_24.wav",
    # Walther PPQ (9mm Pistol + Wet/Dry Suppressed)
    "ppq_behind_1.wav": f"{FFSFX}/Walther%20PPQ/X_38.wav",
    "ppq_near_1.wav": f"{FFSFX}/Walther%20PPQ/X_39.wav",
    "ppq_near_2.wav": f"{FFSFX}/Walther%20PPQ/X_41.wav",
    "ppq_mid_1.wav": f"{FFSFX}/Walther%20PPQ/X_30.wav",
    "ppq_far_1.wav": f"{FFSFX}/Walther%20PPQ/X_31.wav",
    "ppq_sup_beh_1.wav": f"{FFSFX}/Walther%20PPQ/X_42.wav",
    "ppq_sup_beh_2.wav": f"{FFSFX}/Walther%20PPQ/X_46.wav",
    "ppq_sup_near_1.wav": f"{FFSFX}/Walther%20PPQ/X_43.wav",
    "ppq_sup_mid_1.wav": f"{FFSFX}/Walther%20PPQ/X_34.wav",
    # 1911 (.45 ACP Heavy Pistol)
    "m1911_behind_1.wav": f"{FFSFX}/1911/A_35.wav",
    "m1911_near_1.wav": f"{FFSFX}/1911/A_41.wav",
    "m1911_mid_1.wav": f"{FFSFX}/1911/A_33.wav",
    "m1911_far_1.wav": f"{FFSFX}/1911/A_39.wav",
    # Smith & Wesson 642 (Revolver)
    "rev_behind_1.wav": f"{FFSFX}/Smith%20%26%20Wesson%20642/V_24.wav",
    "rev_near_1.wav": f"{FFSFX}/Smith%20%26%20Wesson%20642/V_25.wav",
    "rev_mid_1.wav": f"{FFSFX}/Smith%20%26%20Wesson%20642/V_20.wav",
    "rev_far_1.wav": f"{FFSFX}/Smith%20%26%20Wesson%20642/V_21.wav",
    # Shotguns (Benelli Nova + Mossberg)
    "nova_behind_1.wav": f"{FFSFX}/Nova/O_18.wav",
    "nova_near_1.wav": f"{FFSFX}/Nova/O_19.wav",
    "nova_mid_1.wav": f"{FFSFX}/Nova/O_14.wav",
    "nova_far_1.wav": f"{FFSFX}/Nova/O_15.wav",
    "moss_behind_1.wav": f"{FFSFX}/Mossberg/N_27.wav",
    "moss_near_1.wav": f"{FFSFX}/Mossberg/N_28.wav",
    "moss_mid_1.wav": f"{FFSFX}/Mossberg/N_23.wav",
    # Sniper & Battle Rifles (Tikka .30-06 + Springfield .30-06)
    "tikka_behind_1.wav": f"{FFSFX}/Tikka/W_26.wav",
    "tikka_near_1.wav": f"{FFSFX}/Tikka/W_27.wav",
    "tikka_mid_1.wav": f"{FFSFX}/Tikka/W_22.wav",
    "tikka_far_1.wav": f"{FFSFX}/Tikka/W_23.wav",
    "spring_behind_1.wav": f"{FFSFX}/1917/B_17.wav",
    "spring_mid_1.wav": f"{FFSFX}/1917/B_15.wav",
    "spring_far_1.wav": f"{FFSFX}/1917/B_21.wav",
    # Suppressed Rifle/Sniper (Savage 10 .300 Blackout) & Mechanical
    "savage_sup_beh_1.wav": f"{FFSFX}/Savage%2010%20.300%20Blackout/T_28.wav",
    "savage_sup_near_1.wav": f"{FFSFX}/Savage%2010%20.300%20Blackout/T_29.wav",
    "savage_sup_mid_1.wav": f"{FFSFX}/Savage%2010%20.300%20Blackout/T_20.wav",
    "savage_sup_far_1.wav": f"{FFSFX}/Savage%2010%20.300%20Blackout/T_21.wav",
    "savage_dry_1.wav": f"{FFSFX}/Savage%2010%20.300%20Blackout/T_7.wav",
    # Deases/GunLib strictly CC0-1.0 (NO NonCommercial Remington!)
    "gunlib_awp.ogg": f"{GUNLIB}/awp_shot.ogg",
    "gunlib_deagle.ogg": f"{GUNLIB}/deagle_shot.ogg",
    "gunlib_rpg.ogg": f"{GUNLIB}/rpg_shot.ogg",
    # Open Game SFX Index CC0-1.0 impacts, wood, plate, flesh hits, glass fracture, brass
    "sfx_wood_h0.ogg": f"{SFX_IDX}/impact-sounds/impactWood_heavy_000.ogg",
    "sfx_wood_h1.ogg": f"{SFX_IDX}/impact-sounds/impactWood_heavy_001.ogg",
    "sfx_wood_h2.ogg": f"{SFX_IDX}/impact-sounds/impactWood_heavy_002.ogg",
    "sfx_wood_m0.ogg": f"{SFX_IDX}/impact-sounds/impactWood_medium_000.ogg",
    "sfx_plank_m0.ogg": f"{SFX_IDX}/impact-sounds/impactPlank_medium_000.ogg",
    "sfx_plank_m1.ogg": f"{SFX_IDX}/impact-sounds/impactPlank_medium_001.ogg",
    "sfx_metal_h0.ogg": f"{SFX_IDX}/impact-sounds/impactMetal_heavy_000.ogg",
    "sfx_metal_h1.ogg": f"{SFX_IDX}/impact-sounds/impactMetal_heavy_001.ogg",
    "sfx_metal_h2.ogg": f"{SFX_IDX}/impact-sounds/impactMetal_heavy_002.ogg",
    "sfx_plate_h0.ogg": f"{SFX_IDX}/impact-sounds/impactPlate_heavy_000.ogg",
    "sfx_plate_h1.ogg": f"{SFX_IDX}/impact-sounds/impactPlate_heavy_001.ogg",
    "sfx_plate_m0.ogg": f"{SFX_IDX}/impact-sounds/impactPlate_medium_000.ogg",
    "sfx_mining_0.ogg": f"{SFX_IDX}/impact-sounds/impactMining_000.ogg",
    "sfx_mining_1.ogg": f"{SFX_IDX}/impact-sounds/impactMining_001.ogg",
    "sfx_soft_h0.ogg": f"{SFX_IDX}/impact-sounds/impactSoft_heavy_000.ogg",
    "sfx_soft_h1.ogg": f"{SFX_IDX}/impact-sounds/impactSoft_heavy_001.ogg",
    "sfx_snow_0.ogg": f"{SFX_IDX}/impact-sounds/footstep_snow_000.ogg",
    "sfx_snow_1.ogg": f"{SFX_IDX}/impact-sounds/footstep_snow_001.ogg",
    "sfx_glass_0.ogg": f"{SFX_IDX}/interface-sounds/glass_001.ogg",
    "sfx_glass_1.ogg": f"{SFX_IDX}/interface-sounds/glass_002.ogg",
    "sfx_hit_0.flac": f"{SFX_IDX}/oga-hits-punches/hits/hit01.mp3.flac",
    "sfx_hit_1.flac": f"{SFX_IDX}/oga-hits-punches/hits/hit03.mp3.flac",
    "sfx_hit_2.flac": f"{SFX_IDX}/oga-hits-punches/hits/hit07.mp3.flac",
    "sfx_hit_3.flac": f"{SFX_IDX}/oga-hits-punches/hits/hit12.mp3.flac",
    "sfx_brass_0.wav": f"{SFX_IDX}/oga-rpg-pack/RPG%20Sound%20Pack/inventory/metal-small1.wav",
    "sfx_brass_1.wav": f"{SFX_IDX}/oga-rpg-pack/RPG%20Sound%20Pack/inventory/metal-small2.wav",
    "sfx_brass_2.wav": f"{SFX_IDX}/oga-rpg-pack/RPG%20Sound%20Pack/inventory/metal-small3.wav",
    "sfx_bow.wav": f"{SFX_IDX}/oga-battle/battle_sound_effects/Bow.wav",
    # Archive.org SSE_Library_BULLETS CC0-1.0 real ballistic target/ricochet recordings (lossless FLAC)
    "sse_metal_tgt.flac": f"{SSE_BUL}/" + urllib.parse.quote("IMPACT/BLLTImpt_Shooting gallery; hitting metal targets_CS_USC.flac"),
    "sse_rico_rifle.flac": f"{SSE_BUL}/" + urllib.parse.quote("RICOCHET/BLLTRico_Rifle ricochets_CS_USC.flac"),
}


def find_ffmpeg() -> str:
    exe = shutil.which("ffmpeg")
    if exe:
        return exe
    winget_root = Path.home() / "AppData/Local/Microsoft/WinGet/Packages"
    for p in winget_root.glob("Gyan.FFmpeg*/**/ffmpeg.exe"):
        return str(p)
    raise FileNotFoundError("ffmpeg not found on PATH or WinGet")


def download_cached(url: str, dst: Path) -> Path:
    if dst.exists() and dst.stat().st_size > 256:
        return dst
    dst.parent.mkdir(parents=True, exist_ok=True)
    req = urllib.request.Request(url, headers=HEADERS)
    with urllib.request.urlopen(req, timeout=30) as r:
        data = r.read()
    tmp = dst.with_suffix(dst.suffix + ".tmp")
    tmp.write_bytes(data)
    tmp.replace(dst)
    return dst


def decode_f32_mono(ffmpeg: str, src: Path, sr: int = SR) -> list[float]:
    proc = subprocess.run(
        [ffmpeg, "-hide_banner", "-loglevel", "error", "-i", str(src), "-ac", "1", "-ar", str(sr), "-f", "f32le", "-"],
        capture_output=True,
        check=True,
    )
    arr = array.array("f")
    arr.frombytes(proc.stdout)
    return list(arr)


def extract_events(
    samples: list[float],
    dur_s: float,
    min_gap_s: float = 0.65,
    thresh_ratio: float = 0.16,
    pre_roll_ms: float = 0.5,
    fade_out_ms: float = 45.0,
    sr: int = SR,
) -> list[list[float]]:
    nf = len(samples)
    if nf == 0:
        return []
    gpk = max(abs(x) for x in samples)
    if gpk < 1e-5:
        return []
    thresh = gpk * thresh_ratio
    gap = int(min_gap_s * sr)
    win = int(dur_s * sr)
    pre = int(pre_roll_ms * 0.001 * sr)
    back_search = int(0.014 * sr)

    out_events: list[list[float]] = []
    i = 0
    while i < nf and len(out_events) < 4:
        if abs(samples[i]) >= thresh:
            # Find dominant spike in next 45ms
            pk_end = min(nf, i + int(0.045 * sr))
            pk_idx = max(range(i, pk_end), key=lambda k: abs(samples[k]))
            lpk = abs(samples[pk_idx])
            # Walk back from pk_idx to find exact initial wave front (4.5% of local peak)
            onset = pk_idx
            front = max(0.015, lpk * 0.045)
            for k in range(pk_idx, max(0, pk_idx - back_search), -1):
                if abs(samples[k]) >= front:
                    onset = k
            start = max(0, onset - pre)
            seg = list(samples[start : min(nf, start + win)])
            if len(seg) < win:
                seg.extend([0.0] * (win - len(seg)))
            seg = shape_segment(seg, fade_in_ms=0.35, fade_out_ms=fade_out_ms, sr=sr)
            out_events.append(seg)
            i = start + gap
        else:
            i += 1
    return out_events


def shape_segment(samples: list[float], fade_in_ms: float = 0.35, fade_out_ms: float = 40.0, sr: int = SR) -> list[float]:
    n = len(samples)
    if n == 0:
        return samples
    # Remove any sub-Hz DC offset
    mean_v = sum(samples) / n
    out = [x - mean_v for x in samples]
    fi = min(n, max(1, int(fade_in_ms * 0.001 * sr)))
    for i in range(fi):
        out[i] *= 0.5 * (1.0 - math.cos(math.pi * i / fi))
    fo = min(n, max(1, int(fade_out_ms * 0.001 * sr)))
    for i in range(fo):
        out[n - 1 - i] *= 0.5 * (1.0 - math.cos(math.pi * i / fo))
    return out


def biquad(samples: list[float], mode: str, freq: float, q: float = 0.707, gain_db: float = 0.0, sr: int = SR) -> list[float]:
    w0 = 2.0 * math.pi * max(20.0, min(freq, sr * 0.46)) / sr
    cw = math.cos(w0)
    sw = math.sin(w0)
    alpha = sw / (2.0 * max(0.15, q))
    A = 10.0 ** (gain_db / 40.0)
    if mode == "lp":
        b0, b1, b2 = (1.0 - cw) * 0.5, 1.0 - cw, (1.0 - cw) * 0.5
        a0, a1, a2 = 1.0 + alpha, -2.0 * cw, 1.0 - alpha
    elif mode == "hp":
        b0, b1, b2 = (1.0 + cw) * 0.5, -(1.0 + cw), (1.0 + cw) * 0.5
        a0, a1, a2 = 1.0 + alpha, -2.0 * cw, 1.0 - alpha
    elif mode == "bp":
        b0, b1, b2 = alpha, 0.0, -alpha
        a0, a1, a2 = 1.0 + alpha, -2.0 * cw, 1.0 - alpha
    elif mode == "lowshelf":
        sqA = math.sqrt(A)
        b0 = A * ((A + 1.0) - (A - 1.0) * cw + 2.0 * sqA * alpha)
        b1 = 2.0 * A * ((A - 1.0) - (A + 1.0) * cw)
        b2 = A * ((A + 1.0) - (A - 1.0) * cw - 2.0 * sqA * alpha)
        a0 = (A + 1.0) + (A - 1.0) * cw + 2.0 * sqA * alpha
        a1 = -2.0 * ((A - 1.0) + (A + 1.0) * cw)
        a2 = (A + 1.0) + (A - 1.0) * cw - 2.0 * sqA * alpha
    else:  # peak
        b0 = 1.0 + alpha * A
        b1 = -2.0 * cw
        b2 = 1.0 - alpha * A
        a0 = 1.0 + alpha / A
        a1 = -2.0 * cw
        a2 = 1.0 - alpha / A

    b0 /= a0; b1 /= a0; b2 /= a0; a1 /= a0; a2 /= a0
    x1 = x2 = y1 = y2 = 0.0
    out = [0.0] * len(samples)
    for i, x in enumerate(samples):
        y = b0 * x + b1 * x1 + b2 * x2 - a1 * y1 - a2 * y2
        x2, x1 = x1, x
        y2, y1 = y1, y
        out[i] = y
    return out


def norm_peak(samples: list[float], target: float = 0.90) -> list[float]:
    pk = max((abs(x) for x in samples), default=0.0)
    if pk < 1e-6:
        return list(samples)
    s = target / pk
    return [x * s for x in samples]


def mix_layers(layers: list[tuple[list[float], float, float]], total_s: float, sr: int = SR) -> list[float]:
    """Mixes (buffer, weight, delay_ms) pairs cleanly into an output float buffer."""
    n = int(total_s * sr)
    out = [0.0] * n
    for buf, w, delay_ms in layers:
        if not buf or abs(w) < 1e-6:
            continue
        nb = norm_peak(buf, 1.0)
        d = int(delay_ms * 0.001 * sr)
        for i, v in enumerate(nb):
            idx = i + d
            if 0 <= idx < n:
                out[idx] += v * w
    return out


def chest_punch(f_start: float, f_end: float, decay: float, dur_s: float = 0.09, sr: int = SR) -> list[float]:
    n = int(dur_s * sr)
    out = [0.0] * n
    ph = 0.0
    for i in range(n):
        t = i / sr
        f = f_end + (f_start - f_end) * math.exp(-t * 58.0)
        ph += 2.0 * math.pi * f / sr
        env = min(1.0, t / 0.0007) * math.exp(-t * decay)
        out[i] = math.sin(ph) * env
    return out


def resample_linear(samples: list[float], ratio: float) -> list[float]:
    if not samples or abs(ratio - 1.0) < 1e-4:
        return list(samples)
    n_out = max(1, int(len(samples) / ratio))
    n_in = len(samples)
    out = [0.0] * n_out
    for i in range(n_out):
        pos = i * ratio
        idx = int(pos)
        frac = pos - idx
        s0 = samples[idx] if idx < n_in else 0.0
        s1 = samples[idx + 1] if (idx + 1) < n_in else s0
        out[i] = s0 + (s1 - s0) * frac
    return out


def master_and_write_wav(
    ffmpeg: str,
    samples: list[float],
    dst: Path,
    eq_chain: str,
    compress: bool = True,
    target_peak: float = 0.91,
    fade_out_ms: float = 45.0,
    comp_args: str = "acompressor=threshold=-25dB:ratio=5.2:attack=0.8:release=62:makeup=9.0dB:knee=5dB",
    decay_after_s: float | None = None,
    decay_rate: float = 0.0,
) -> None:
    dst.parent.mkdir(parents=True, exist_ok=True)
    # Soft pre-saturation catches sub-millisecond spikes while lifting ballistic body
    pre = [math.tanh(x * 1.45) / math.tanh(1.45) for x in norm_peak(samples, 0.96)]
    if decay_after_s is not None and decay_rate > 0.0:
        for i in range(len(pre)):
            t = i / SR
            if t > decay_after_s:
                pre[i] *= math.exp(-(t - decay_after_s) * decay_rate)
    raw_bytes = array.array("f", pre).tobytes()

    filters = ["highpass=f=32"]
    if eq_chain:
        filters.append(eq_chain)
    if compress and comp_args:
        filters.append(comp_args)
    filters.append("alimiter=limit=0.90:attack=0.4:release=32")

    proc = subprocess.run(
        [
            ffmpeg, "-y", "-hide_banner", "-loglevel", "error",
            "-f", "f32le", "-ar", str(SR), "-ac", "1", "-i", "-",
            "-af", ",".join(filters),
            "-f", "f32le", "-ar", str(SR), "-ac", "1", "-",
        ],
        input=raw_bytes,
        capture_output=True,
        check=True,
    )
    arr = array.array("f")
    arr.frombytes(proc.stdout)
    final = list(arr)
    if decay_after_s is not None and decay_rate > 0.0:
        for i in range(len(final)):
            t = i / SR
            if t > decay_after_s:
                final[i] *= math.exp(-(t - decay_after_s) * (decay_rate * 0.75))
    final = shape_segment(final, fade_in_ms=0.25, fade_out_ms=fade_out_ms, sr=SR)
    final = norm_peak(final, target_peak)

    with wave.open(str(dst), "wb") as wf:
        wf.setnchannels(1)
        wf.setsampwidth(2)
        wf.setframerate(SR)
        pcm = bytearray()
        for s in final:
            pcm.extend(struct.pack("<h", int(max(-1.0, min(1.0, s)) * 32767.0)))
        wf.writeframes(bytes(pcm))


def pick(bank: dict[str, list[list[float]]], key: str, idx: int) -> list[float]:
    ev = bank.get(key) or []
    if not ev:
        raise RuntimeError(f"No extracted audio events for '{key}'")
    return ev[idx % len(ev)]


def build_gunfire_assets(ffmpeg: str, bank: dict[str, list[list[float]]]) -> list[str]:
    generated: list[str] = []

    def emit_variants(
        base: str,
        recipes: list[tuple[list[tuple[list[float], float, float]], float, str, float]],
        decay_after_s: float | None = None,
        decay_rate: float = 0.0,
    ):
        for vi, (layers, dur, eq, pk) in enumerate(recipes):
            mixed = mix_layers(layers, dur)
            p_var = AUD_OUT / f"{base}_{vi}.wav"
            master_and_write_wav(
                ffmpeg, mixed, p_var, eq, compress=True, target_peak=pk, fade_out_ms=65.0,
                decay_after_s=decay_after_s, decay_rate=decay_rate,
            )
            generated.append(p_var.name)
            if vi == 0:
                p_main = AUD_OUT / f"{base}.wav"
                shutil.copyfile(p_var, p_main)
                generated.append(p_main.name)

    # 1. Assault Rifle 5.56 (AR-15 / M4 / MK18): behind punch + near crack + mid body + far outdoor tail
    emit_variants("shot_rifle", [
        ([
            (pick(bank, "ar_behind_1", i), 0.56, 0.0),
            (pick(bank, "ar_near_1" if i < 2 else "ar_near_2", i), 0.44, 0.2),
            (pick(bank, "ar_mid_1" if i < 2 else "ar_mid_2", i), 0.62, 1.8),
            (biquad(pick(bank, "ar_far_1" if i < 2 else "ar_far_2", i), "hp", 135.0), 0.54, 5.5),
            (chest_punch(145.0, 52.0, 32.0), 0.28, 0.0),
        ], 0.82, "lowshelf=f=125:g=3.8,equalizer=f=3200:t=q:w=1.2:g=2.5,highshelf=f=7500:g=1.8", 0.92)
        for i in range(3)
    ])

    # 2. AK-47 / SCAR-H Heavy 7.62 Rifle: throaty low-mid bark + sharp steel receiver snap
    emit_variants("shot_ak", [
        ([
            (pick(bank, "ak_behind_1" if i < 2 else "ak_behind_2", i), 0.56, 0.0),
            (pick(bank, "ak_near_1" if i < 2 else "ak_near_2", i), 0.46, 0.2),
            (pick(bank, "ak_mid_1" if i < 2 else "ak_mid_2", i), 0.64, 2.0),
            (biquad(pick(bank, "ak_far_1" if i < 2 else "ak_far_2", i), "hp", 125.0), 0.52, 6.0),
            (chest_punch(130.0, 46.0, 28.0), 0.34, 0.0),
        ], 0.86, "lowshelf=f=110:g=4.8,equalizer=f=2400:t=q:w=1.1:g=2.8", 0.93)
        for i in range(3)
    ])

    # 3. SMG (Carl Gustav M45 + PPSh): tight, rapid-fire crisp 9mm/7.62x25 bark
    emit_variants("shot_smg", [
        ([
            (pick(bank, "m45_behind_1" if i < 2 else "m45_behind_2", i), 0.58, 0.0),
            (pick(bank, "m45_near_1" if i < 2 else "m45_near_2", i), 0.48, 0.1),
            (pick(bank, "ppsh_behind_1" if i % 2 == 0 else "ppsh_near_1", i), 0.42, 0.8),
            (pick(bank, "m45_mid_1", i), 0.52, 1.6),
            (biquad(pick(bank, "m45_far_1", i), "hp", 180.0), 0.32, 4.5),
            (chest_punch(165.0, 62.0, 38.0), 0.26, 0.0),
        ], 0.48, "lowshelf=f=135:g=3.2,equalizer=f=3600:t=q:w=1.3:g=3.0", 0.91)
        for i in range(3)
    ])

    # 4. Heavy Belt-Fed LMG: muscular 7.62+.30-06 bark + metallic bolt chatter
    emit_variants("shot_lmg", [
        ([
            (pick(bank, "ak_behind_1" if i % 2 == 0 else "ak_behind_2", i), 0.48, 0.0),
            (pick(bank, "spring_behind_1", i), 0.36, 0.4),
            (pick(bank, "spring_mid_1", i), 0.46, 2.2),
            (biquad(pick(bank, "savage_dry_1", 0), "hp", 2000.0), 0.16, 18.0 + i * 3.0),
            (biquad(pick(bank, "ak_far_1", i), "hp", 125.0), 0.34, 6.0),
            (chest_punch(122.0, 44.0, 28.0), 0.28, 0.0),
        ], 0.86, "lowshelf=f=105:g=4.8,equalizer=f=2200:t=q:w=1.0:g=2.5", 0.93)
        for i in range(3)
    ])

    # 5. Service 9mm Pistol (Walther PPQ): snappy slide whip-crack
    emit_variants("shot_pistol", [
        ([
            (pick(bank, "ppq_behind_1", i), 0.54, 0.0),
            (pick(bank, "ppq_near_1" if i < 2 else "ppq_near_2", i), 0.48, 0.2),
            (pick(bank, "ppq_mid_1", i), 0.40, 1.5),
            (biquad(pick(bank, "ppq_far_1", i), "hp", 170.0), 0.26, 4.5),
            (chest_punch(160.0, 62.0, 40.0), 0.19, 0.0),
        ], 0.56, "lowshelf=f=135:g=2.5,equalizer=f=3400:t=q:w=1.2:g=3.2", 0.90)
        for i in range(3)
    ])

    # 6. Heavy .45/.50 Pistol (1911 + CC0 Deagle): weighty cannon punch
    emit_variants("shot_deagle", [
        ([
            (pick(bank, "m1911_behind_1", i), 0.54, 0.0),
            (pick(bank, "m1911_near_1", i), 0.46, 0.2),
            (pick(bank, "m1911_mid_1", i), 0.46, 1.8),
            (pick(bank, "gunlib_deagle", 0), 0.34, 0.5),
            (biquad(pick(bank, "m1911_far_1", i), "hp", 140.0), 0.30, 5.0),
            (chest_punch(138.0, 48.0, 32.0), 0.28, 0.0),
        ], 0.72, "lowshelf=f=110:g=4.2,equalizer=f=2800:t=q:w=1.1:g=2.8", 0.93)
        for i in range(3)
    ])

    # 7. Revolver (.357 / .44 Magnum): sharp cylinder-gap crack + open barrel bark
    emit_variants("shot_revolver", [
        ([
            (pick(bank, "rev_behind_1", i), 0.54, 0.0),
            (pick(bank, "rev_near_1", i), 0.48, 0.1),
            (pick(bank, "m1911_near_1", i), 0.28, 0.4),
            (pick(bank, "rev_mid_1", i), 0.46, 1.6),
            (biquad(pick(bank, "rev_far_1", i), "hp", 145.0), 0.34, 5.0),
            (chest_punch(142.0, 50.0, 34.0), 0.26, 0.0),
        ], 0.74, "lowshelf=f=120:g=3.6,equalizer=f=3600:t=q:w=1.4:g=3.8", 0.93)
        for i in range(3)
    ])

    # 8. Pump 12-Gauge Shotgun (Benelli Nova): massive buckshot chest blast
    emit_variants("shot_shotgun", [
        ([
            (pick(bank, "nova_behind_1", i), 0.58, 0.0),
            (pick(bank, "nova_near_1", i), 0.46, 0.2),
            (pick(bank, "moss_behind_1", i), 0.28, 0.6),
            (pick(bank, "nova_mid_1", i), 0.50, 2.2),
            (biquad(pick(bank, "nova_far_1", i), "hp", 95.0), 0.38, 6.5),
            (chest_punch(102.0, 38.0, 22.0, dur_s=0.14), 0.38, 0.0),
        ], 0.96, "lowshelf=f=90:g=5.8,equalizer=f=2200:t=q:w=1.0:g=2.4", 0.94)
        for i in range(3)
    ])

    # 9. Semi/Auto 12-Gauge Shotgun (Mossberg + Benelli Nova — 100% CC0-1.0!)
    emit_variants("shot_autoshotgun", [
        ([
            (pick(bank, "moss_behind_1", i), 0.54, 0.0),
            (pick(bank, "nova_behind_1", i + 1), 0.32, 0.5),
            (pick(bank, "moss_near_1", i), 0.44, 0.2),
            (pick(bank, "moss_mid_1", i), 0.46, 2.0),
            (biquad(pick(bank, "nova_far_1", i), "hp", 120.0), 0.26, 5.5),
            (chest_punch(108.0, 40.0, 26.0, dur_s=0.12), 0.34, 0.0),
        ], 0.72, "lowshelf=f=95:g=5.0,equalizer=f=2400:t=q:w=1.1:g=2.5", 0.93)
        for i in range(3)
    ])

    # 10. Bolt-Action Sniper (Tikka T3 .30-06 + Springfield 1917): blazing crack + canyon valley decay
    emit_variants("shot_sniper", [
        ([
            (pick(bank, "tikka_behind_1", i), 0.54, 0.0),
            (pick(bank, "tikka_near_1", i), 0.48, 0.2),
            (pick(bank, "spring_behind_1", i), 0.30, 0.6),
            (pick(bank, "tikka_mid_1", i), 0.52, 2.5),
            (biquad(pick(bank, "tikka_far_1", i), "hp", 105.0), 0.46, 7.0),
            (chest_punch(112.0, 40.0, 24.0, dur_s=0.13), 0.34, 0.0),
        ], 1.15, "lowshelf=f=95:g=5.2,equalizer=f=3100:t=q:w=1.2:g=3.2", 0.94)
        for i in range(3)
    ])

    # 11. Anti-Materiel .50 BMG (AWP CC0 + pitch-dropped Springfield .30-06 + valley boom)
    awp_ev = pick(bank, "gunlib_awp", 0)
    spring_low = resample_linear(pick(bank, "spring_mid_1", 0), 0.78)
    far_boom = resample_linear(pick(bank, "spring_far_1", 0), 0.84)
    emit_variants("shot_50bmg", [
        ([
            (awp_ev, 0.50, 0.0),
            (spring_low, 0.46, 0.8),
            (pick(bank, "tikka_near_1", i), 0.38, 0.3),
            (biquad(far_boom, "hp", 75.0), 0.48, 7.5 + i * 2.0),
            (chest_punch(88.0, 32.0, 17.0, dur_s=0.18), 0.44, 0.0),
        ], 1.28, "lowshelf=f=78:g=6.5,equalizer=f=2400:t=q:w=1.0:g=3.0", 0.95)
        for i in range(3)
    ])

    # 12. Suppressed Firearms (real Savage .300 Blackout + Walther PPQ suppressed + bolt click!)
    dry_click = biquad(pick(bank, "savage_dry_1", 0)[: int(0.06 * SR)], "hp", 1800.0)
    emit_variants("shot_silenced_pistol", [
        ([
            (pick(bank, "ppq_sup_beh_1" if i == 0 else "ppq_sup_beh_2", i), 0.65, 0.0),
            (pick(bank, "ppq_sup_near_1", i), 0.42, 0.3),
            (pick(bank, "ppq_sup_mid_1", i), 0.25, 2.0),
            (dry_click, 0.30, 12.0),
            (chest_punch(145.0, 58.0, 52.0, dur_s=0.05), 0.24, 0.0),
        ], 0.26, "lowshelf=f=120:g=3.0,lowpass=f=7200", 0.86)
        for i in range(2)
    ])
    emit_variants("shot_silenced_smg", [
        ([
            (pick(bank, "ppq_sup_beh_2" if i == 0 else "ppq_sup_beh_1", i), 0.60, 0.0),
            (pick(bank, "ppq_sup_near_1", i), 0.45, 0.2),
            (dry_click, 0.36, 9.0),
            (chest_punch(155.0, 65.0, 55.0, dur_s=0.045), 0.22, 0.0),
        ], 0.24, "lowshelf=f=140:g=2.5,equalizer=f=2200:t=q:w=1.2:g=2.2,lowpass=f=8200", 0.86)
        for i in range(2)
    ])
    emit_variants("shot_silenced_rifle", [
        ([
            (pick(bank, "savage_sup_beh_1", i)[: int(0.16 * SR)], 0.66, 0.0),
            (pick(bank, "savage_sup_near_1", i)[: int(0.18 * SR)], 0.48, 0.3),
            (pick(bank, "savage_sup_mid_1", i)[: int(0.24 * SR)], 0.34, 2.5),
            (dry_click, 0.34, 14.0),
            (chest_punch(130.0, 52.0, 44.0, dur_s=0.06), 0.30, 0.0),
        ], 0.34, "lowshelf=f=110:g=3.6,equalizer=f=2800:t=q:w=1.2:g=1.8,lowpass=f=8800", 0.88)
        for i in range(2)
    ], decay_after_s=0.07, decay_rate=11.0)
    emit_variants("shot_silenced_sniper", [
        ([
            (pick(bank, "savage_sup_beh_1", i)[: int(0.16 * SR)], 0.64, 0.0),
            (pick(bank, "savage_sup_near_1", i)[: int(0.18 * SR)], 0.48, 0.2),
            (biquad(pick(bank, "savage_sup_far_1", i), "hp", 130.0), 0.36, 5.0),
            (dry_click, 0.28, 22.0),
            (chest_punch(110.0, 42.0, 34.0, dur_s=0.08), 0.36, 0.0),
        ], 0.48, "lowshelf=f=95:g=4.2,equalizer=f=2400:t=q:w=1.2:g=2.0,lowpass=f=8500", 0.89)
        for i in range(2)
    ], decay_after_s=0.09, decay_rate=7.5)
    shutil.copyfile(AUD_OUT / "shot_silenced_rifle_0.wav", AUD_OUT / "shot_silenced.wav")
    generated.append("shot_silenced.wav")

    # 13. Clean Launcher & Crossbow onset trimming (CC0-1.0)
    rpg_ev = pick(bank, "gunlib_rpg", 0)[: int(0.95 * SR)]
    master_and_write_wav(
        ffmpeg,
        mix_layers([(rpg_ev, 0.88, 0.0), (chest_punch(72.0, 32.0, 14.0, dur_s=0.22), 0.50, 0.0)], 0.95),
        AUD_OUT / "shot_launcher.wav",
        "lowshelf=f=85:g=5.5,equalizer=f=1600:t=q:w=1.0:g=2.0",
        compress=True,
        target_peak=0.92,
        fade_out_ms=95.0,
        decay_after_s=0.18,
        decay_rate=3.2,
    )
    generated.append("shot_launcher.wav")

    bow_ev = pick(bank, "sfx_bow", 0)
    master_and_write_wav(
        ffmpeg,
        mix_layers([(bow_ev, 0.88, 0.0), (chest_punch(165.0, 82.0, 38.0, dur_s=0.06), 0.16, 0.0)], 0.40),
        AUD_OUT / "shot_crossbow.wav",
        "equalizer=f=2400:t=q:w=1.2:g=2.5",
        compress=True,
        target_peak=0.88,
        fade_out_ms=40.0,
    )
    generated.append("shot_crossbow.wav")

    # 14. Far Outdoor Gunfire Tails (for 3D distance layering > 14m!)
    for tail_name, keys in (
        ("shot_dist_rifle", ("ar_far_1", "ak_far_1")),
        ("shot_dist_heavy", ("tikka_far_1", "spring_far_1")),
        ("shot_dist_pistol", ("ppq_far_1", "m1911_far_1")),
    ):
        for i, k in enumerate(keys):
            tail_raw = biquad(biquad(pick(bank, k, i), "hp", 160.0), "lp", 5200.0)
            p_var = AUD_OUT / f"{tail_name}_{i}.wav"
            master_and_write_wav(ffmpeg, tail_raw[: int(1.05 * SR)], p_var, "", compress=True, target_peak=0.86, fade_out_ms=95.0)
            generated.append(p_var.name)

    return generated


def synth_nwave(duration: float, offset_s: float, width_s: float, amp: float = 1.0) -> list[float]:
    """Asymmetric supersonic ballistic N-wave pressure shockwave."""
    n = int(duration * SR)
    out = [0.0] * n
    for i in range(n):
        u = ((i / SR) - offset_s) / width_s
        if abs(u) < 4.5:
            # Derivative of Gaussian -> sharp N-wave snap!
            out[i] = -u * math.exp(-0.5 * u * u) * 1.65 * amp
    return out


def build_impact_and_hit_assets(ffmpeg: str, bank: dict[str, list[list[float]]]) -> list[str]:
    generated: list[str] = []

    def write_var(
        base: str,
        samples: list[float],
        vi: int,
        eq: str,
        compress: bool = True,
        pk: float = 0.90,
        fade_ms: float = 32.0,
        decay_after_s: float | None = None,
        decay_rate: float = 0.0,
    ):
        p_var = AUD_OUT / f"{base}_{vi}.wav"
        master_and_write_wav(
            ffmpeg, samples, p_var, eq, compress=compress, target_peak=pk, fade_out_ms=fade_ms,
            comp_args="acompressor=threshold=-20dB:ratio=3.0:attack=0.8:release=38:makeup=4.0dB:knee=4dB",
            decay_after_s=decay_after_s, decay_rate=decay_rate,
        )
        generated.append(p_var.name)
        if vi == 0:
            p_main = AUD_OUT / f"{base}.wav"
            shutil.copyfile(p_var, p_main)
            generated.append(p_main.name)

    # 1. ImpactConcrete (0=Concrete/Masonry): <1ms supersonic chip snap + dense concrete mass thump + discrete aggregate debris
    for vi in range(4):
        rng = random.Random(510 + vi)
        dur = 0.24
        n = int(dur * SR)
        noise = [rng.random() * 2.0 - 1.0 for _ in range(n)]
        snap_hp = biquad(noise, "bp", 3100.0 + vi * 350.0, 0.9)
        grit_bp = biquad(noise, "bp", 1650.0 + vi * 220.0, 1.3)
        phys_crack = [0.0] * n
        for i in range(n):
            t = i / SR
            crack = (noise[i] * 0.55 + snap_hp[i] * 0.85) * math.exp(-t * 210.0)
            # Scattered discrete masonry chip bounces between 18ms and 145ms
            chips = 0.0
            for ci in range(5):
                t_c = 0.018 + ci * 0.022 + (vi * 0.004)
                dt = t - t_c
                if 0.0 <= dt < 0.018:
                    chips += grit_bp[i] * math.exp(-dt * 240.0) * (0.42 * (0.76 ** ci))
            phys_crack[i] = crack + chips
        stone_body = biquad(pick(bank, "sfx_mining_0" if vi % 2 == 0 else "sfx_mining_1", 0)[: int(0.065 * SR)], "lp", 680.0)
        shard_head = biquad(pick(bank, "sfx_glass_0" if vi % 2 == 0 else "sfx_glass_1", 0)[: int(0.018 * SR)], "hp", 2600.0)
        mixed = mix_layers([
            (phys_crack, 0.66, 0.0),
            (stone_body, 0.44, 0.5),
            (shard_head, 0.34, 0.0),
            (chest_punch(135.0, 52.0, 55.0, dur_s=0.05), 0.30, 0.0),
        ], dur)
        write_var("impact_concrete", mixed, vi, "lowshelf=f=120:g=2.5,equalizer=f=2800:t=q:w=1.0:g=3.2", True, 0.90, 35.0)

    # 2. ImpactMetal (1=Steel/Armor): razor-sharp supersonic lead-splatter snap + true AR500 inharmonic plate ring
    steel_ratios = [1.0, 1.59, 2.13, 2.71, 3.44]
    base_freqs = [1460.0, 1720.0, 1980.0, 1590.0]
    for vi in range(4):
        rng = random.Random(610 + vi)
        dur = 0.30
        n = int(dur * SR)
        noise = [rng.random() * 2.0 - 1.0 for _ in range(n)]
        ping = [0.0] * n
        f0 = base_freqs[vi]
        for i in range(n):
            t = i / SR
            lead_spall = noise[i] * math.exp(-t * 260.0) * 0.95
            modes = 0.0
            for mi, r in enumerate(steel_ratios):
                # Subtle pitch dispersion on impact strike for authentic steel flex
                f_mode = f0 * r * (1.0 + 0.014 * math.exp(-t * 90.0))
                modes += math.sin(2.0 * math.pi * f_mode * t) * math.exp(-t * (14.0 + mi * 7.5)) * (0.48 / (mi + 1))
            ping[i] = lead_spall + modes
        real_metal = pick(bank, f"sfx_metal_h{vi % 3}", 0)
        real_plate = pick(bank, "sfx_plate_h0" if vi % 2 == 0 else "sfx_plate_h1", 0)
        sse_metal = pick(bank, "sse_metal_tgt", vi % max(1, len(bank.get("sse_metal_tgt", [])))) if bank.get("sse_metal_tgt") else []
        layers = [
            (ping, 0.56, 0.0),
            (biquad(real_metal, "hp", 180.0), 0.45, 0.0),
            (biquad(real_plate, "hp", 280.0), 0.32, 0.8),
            (chest_punch(180.0, 72.0, 52.0, dur_s=0.04), 0.22, 0.0),
        ]
        if sse_metal:
            layers.append((biquad(sse_metal[: int(0.18 * SR)], "hp", 750.0), 0.24, 0.0))
        write_var("impact_metal", mix_layers(layers, dur), vi, "equalizer=f=2400:t=q:w=1.2:g=3.2,highshelf=f=5500:g=2.0", True, 0.91, 45.0)

    # 3. ImpactWood (2=Wood/Crates): real CC0 plank/wood crack + high-freq splinter fracture + crate box thud
    for vi in range(4):
        rng = random.Random(710 + vi)
        dur = 0.24
        n = int(dur * SR)
        noise = [rng.random() * 2.0 - 1.0 for _ in range(n)]
        splinter_bp = biquad(noise, "bp", 2900.0 + vi * 260.0, 1.4)
        splinter = [0.0] * n
        for i in range(n):
            t = i / SR
            s1 = splinter_bp[i] * math.exp(-t * 145.0) * 0.85
            s2 = splinter_bp[i] * math.exp(-max(0.0, t - 0.024) * 165.0) * 0.48 if t >= 0.024 else 0.0
            s3 = splinter_bp[i] * math.exp(-max(0.0, t - 0.052) * 185.0) * 0.26 if t >= 0.052 else 0.0
            splinter[i] = s1 + s2 + s3
        wood_h = pick(bank, f"sfx_wood_h{vi % 3}", 0)
        plank = pick(bank, f"sfx_plank_m{vi % 2}", 0)
        layers = [
            (wood_h, 0.56, 0.0),
            (plank, 0.42, 0.4),
            (splinter, 0.48, 0.0),
            (chest_punch(210.0, 88.0, 48.0, dur_s=0.05), 0.28, 0.0),
        ]
        write_var("impact_wood", mix_layers(layers, dur), vi, "lowshelf=f=220:g=2.5,equalizer=f=2700:t=q:w=1.2:g=3.0", True, 0.90, 38.0)

    # 4. ImpactSand (3=Sand/Earth/Snow): tight entry crack + soft thud + short particulate puff
    for vi in range(4):
        rng = random.Random(810 + vi)
        dur = 0.19
        n = int(dur * SR)
        noise = [rng.random() * 2.0 - 1.0 for _ in range(n)]
        puff_bp = biquad(noise, "bp", 2100.0 + vi * 240.0, 0.85)
        sand_spray = [
            noise[i] * math.exp(-(i / SR) * 240.0) * 0.65 +
            puff_bp[i] * math.exp(-(i / SR) * 32.0) * 0.68
            for i in range(n)
        ]
        soft = pick(bank, f"sfx_soft_h{vi % 2}", 0)
        snow = pick(bank, f"sfx_snow_{vi % 2}", 0)
        layers = [
            (sand_spray, 0.62, 0.0),
            (soft, 0.40, 0.0),
            (snow, 0.35, 1.5),
            (chest_punch(115.0, 48.0, 52.0, dur_s=0.045), 0.34, 0.0),
        ]
        write_var("impact_sand", mix_layers(layers, dur), vi, "lowshelf=f=105:g=3.0,lowpass=f=6800", True, 0.88, 35.0, decay_after_s=0.03, decay_rate=16.0)

    # 5. ImpactFlesh (Organic kinetic bullet impact): <1ms supersonic gear/skin snap + dense hydrodynamic tissue cavity thump
    for vi in range(4):
        rng = random.Random(910 + vi)
        dur = 0.16
        n = int(dur * SR)
        noise = [rng.random() * 2.0 - 1.0 for _ in range(n)]
        slap_bp = biquad(noise, "bp", 2150.0 + vi * 210.0, 1.1)
        flesh_lp = biquad(noise, "lp", 520.0, 0.9)
        cavity = [
            slap_bp[i] * math.exp(-(i / SR) * 145.0) * 0.85 +
            flesh_lp[i] * math.exp(-(i / SR) * 42.0) * 0.72
            for i in range(n)
        ]
        real_hit = biquad(pick(bank, f"sfx_hit_{vi % 4}", 0)[: int(0.12 * SR)], "lp", 3400.0)
        layers = [
            (cavity, 0.58, 0.0),
            (real_hit, 0.52, 0.0),
            (chest_punch(132.0, 44.0, 42.0, dur_s=0.075), 0.52, 0.0),
        ]
        write_var("impact_flesh", mix_layers(layers, dur), vi, "lowshelf=f=110:g=4.2,equalizer=f=2200:t=q:w=1.2:g=2.0,lowpass=f=5400", True, 0.90, 28.0, decay_after_s=0.025, decay_rate=18.0)

    # 6. Ricochet: <1ms hard spark + spinning tumbling high-velocity Doppler scream + real SSE CC0 slice
    for vi in range(4):
        rng = random.Random(1010 + vi)
        dur = 0.32
        n = int(dur * SR)
        noise = [rng.random() * 2.0 - 1.0 for _ in range(n)]
        whine = [0.0] * n
        ph = 0.0
        f_start = 4200.0 + vi * 380.0
        f_end = 520.0 + vi * 70.0
        spin_hz = 78.0 + vi * 19.0
        for i in range(n):
            t = i / SR
            spark = noise[i] * math.exp(-t * 220.0) * 0.90
            freq = f_end + (f_start - f_end) * math.exp(-t * (8.5 + vi * 1.1))
            ph += 2.0 * math.pi * freq / SR
            # Rotational tumble modulation makes ricochet sound mechanical/spinning rather than a pure whistle
            tumble = 0.62 + 0.38 * math.sin(2.0 * math.pi * spin_hz * t)
            env = math.exp(-t * 10.5)
            z = (math.sin(ph) * 0.72 + math.sin(ph * 2.03) * 0.28) * tumble * env * 0.75
            whine[i] = spark + z
        rico_bank = bank.get("sse_rico_rifle") or []
        layers: list[tuple[list[float], float, float]] = [
            (whine, 0.72, 0.0),
            (biquad(pick(bank, f"sfx_metal_h{vi % 3}", 0)[: int(0.05 * SR)], "hp", 1400.0), 0.38, 0.0),
        ]
        if rico_bank:
            sl = biquad(rico_bank[vi % len(rico_bank)][: int(0.24 * SR)], "hp", 750.0)
            layers.append((sl, 0.34, 2.0))
        write_var("ricochet", mix_layers(layers, dur), vi, "equalizer=f=2600:t=q:w=1.0:g=3.0", True, 0.89, 45.0, decay_after_s=0.05, decay_rate=8.5)

    # 7. BulletWhiz: Supersonic Mach N-wave snap + air-rip (unsuppressed) AND stealth Subsonic air-zip (silenced)
    for vi in range(4):
        rng = random.Random(1110 + vi)
        dur = 0.21
        n = int(dur * SR)
        noise = [rng.random() * 2.0 - 1.0 for _ in range(n)]
        bp = biquad(noise, "bp", 2300.0 + vi * 260.0, 1.0)
        whiz = [0.0] * n
        nwave = synth_nwave(dur, 0.008, 0.00028, amp=1.0)
        for i in range(n):
            t = i / SR
            doppler = math.exp(-((t - 0.036) / 0.026) ** 2)
            whiz[i] = nwave[i] * 0.95 + (noise[i] * 0.25 + bp[i] * 0.85) * doppler * 0.72
        write_var("bullet_whiz", whiz, vi, "highpass=f=220,equalizer=f=3200:t=q:w=1.2:g=3.0", True, 0.90, 30.0)

    for vi in range(2):
        rng = random.Random(1150 + vi)
        dur = 0.16
        n = int(dur * SR)
        noise = [rng.random() * 2.0 - 1.0 for _ in range(n)]
        bp = biquad(noise, "bp", 1250.0 + vi * 220.0, 0.9)
        sub_whiz = [bp[i] * math.exp(-((i / SR - 0.032) / 0.022) ** 2) * 0.90 for i in range(n)]
        write_var("bullet_whiz_sub", sub_whiz, vi, "lowpass=f=4500", False, 0.84, 30.0)

    # 8. ArmorHit (2D tactical ceramic/kevlar feedback, instant 0ms onset)
    for vi in range(3):
        rng = random.Random(1210 + vi)
        dur = 0.17
        n = int(dur * SR)
        noise = [rng.random() * 2.0 - 1.0 for _ in range(n)]
        ceramic = [
            (math.sin(2.0 * math.pi * (1620.0 + vi * 140.0) * (i / SR)) * 0.45 +
             math.sin(2.0 * math.pi * (2880.0 + vi * 190.0) * (i / SR)) * 0.35 +
             noise[i] * 0.65) * math.exp(-(i / SR) * 68.0)
            for i in range(n)
        ]
        plate = pick(bank, "sfx_plate_h0" if vi % 2 == 0 else "sfx_plate_h1", 0)[: int(0.14 * SR)]
        layers = [
            (ceramic, 0.56, 0.0),
            (biquad(plate, "hp", 320.0), 0.46, 0.0),
            (chest_punch(120.0, 50.0, 44.0, dur_s=0.065), 0.42, 0.0),
        ]
        write_var("armor_hit", mix_layers(layers, dur), vi, "lowshelf=f=130:g=3.2,equalizer=f=2400:t=q:w=1.2:g=3.0", True, 0.89, 25.0)

    # 9. ArmorBreak (<1ms ceramic plate fracture + heavy kinetic shatter + falling shard rattle)
    for vi in range(2):
        rng = random.Random(1310 + vi)
        dur = 0.36
        n = int(dur * SR)
        noise = [rng.random() * 2.0 - 1.0 for _ in range(n)]
        crack = [noise[i] * math.exp(-(i / SR) * 140.0) * 0.90 for i in range(n)]
        shatter1 = biquad(pick(bank, "sfx_glass_0", 0), "hp", 1800.0)
        shatter2 = biquad(pick(bank, "sfx_glass_1", 0), "hp", 2400.0)
        plate = biquad(pick(bank, "sfx_plate_h0" if vi == 0 else "sfx_plate_m0", 0), "hp", 280.0)
        layers = [
            (crack, 0.45, 0.0),
            (plate, 0.55, 0.0),
            (shatter1, 0.52, 0.5),
            (shatter2, 0.36, 22.0),
            (chest_punch(96.0, 38.0, 26.0, dur_s=0.11), 0.50, 0.0),
        ]
        write_var("armor_break", mix_layers(layers, dur), vi, "lowshelf=f=110:g=4.0,equalizer=f=3400:t=q:w=1.1:g=3.5", True, 0.92, 42.0)

    # 10. Hitmarker: crisp modern tactical needle-tick + tight tactile punch (NO microwave beep!)
    for vi in range(3):
        rng = random.Random(1410 + vi)
        dur = 0.068
        n = int(dur * SR)
        noise = [rng.random() * 2.0 - 1.0 for _ in range(n)]
        tick_bp = biquad(noise, "bp", 3400.0 + vi * 250.0, 1.5)
        hm = [0.0] * n
        for i in range(n):
            t = i / SR
            snap = tick_bp[i] * math.exp(-t * 160.0) * 0.95
            wood_click = (
                math.sin(2.0 * math.pi * (2450.0 + vi * 140.0) * t) * 0.45 +
                math.sin(2.0 * math.pi * (4120.0 + vi * 180.0) * t) * 0.35
            ) * math.exp(-t * 135.0)
            thump = math.sin(2.0 * math.pi * 155.0 * t) * math.exp(-t * 85.0) * 0.42
            hm[i] = snap + wood_click * 0.65 + thump
        write_var("hitmarker", hm, vi, "highpass=f=85,equalizer=f=3200:t=q:w=1.5:g=3.0", False, 0.85, 16.0)

    # 11. Headshot: razor-sharp ballistic helmet dink + crisp skull/kevlar crunch (NO chime chord!)
    for vi in range(3):
        rng = random.Random(1510 + vi)
        dur = 0.16
        n = int(dur * SR)
        noise = [rng.random() * 2.0 - 1.0 for _ in range(n)]
        crunch_bp = biquad(noise, "bp", 2600.0 + vi * 220.0, 1.1)
        hs = [0.0] * n
        for i in range(n):
            t = i / SR
            bone_crack = (noise[i] * 0.4 + crunch_bp[i] * 0.9) * math.exp(-t * 115.0)
            # Crisp damped steel-kevlar helmet ring (not musical)
            dink = (
                math.sin(2.0 * math.pi * (2380.0 + vi * 110.0) * t) * 0.52 +
                math.sin(2.0 * math.pi * (3790.0 + vi * 160.0) * t) * 0.40 +
                math.sin(2.0 * math.pi * 5420.0 * t) * 0.18
            ) * math.exp(-t * 44.0)
            hs[i] = bone_crack * 0.72 + dink * 0.68
        wood_snap = pick(bank, f"sfx_wood_m0", 0)[: int(0.05 * SR)]
        layers = [
            (hs, 0.76, 0.0),
            (biquad(wood_snap, "hp", 1400.0), 0.35, 0.0),
            (chest_punch(138.0, 48.0, 44.0, dur_s=0.07), 0.45, 0.0),
        ]
        write_var("headshot", mix_layers(layers, dur), vi, "lowshelf=f=120:g=3.2,equalizer=f=3100:t=q:w=1.4:g=4.0", True, 0.92, 28.0)

    # 12. ShellClink: crisp brass casing floor bounces (3 variants, plays after 230-320ms delay)
    for vi in range(3):
        dur = 0.17
        n = int(dur * SR)
        f1 = 4150.0 + vi * 260.0
        f2 = 6480.0 + vi * 310.0
        synth_clink = [0.0] * n
        for i in range(n):
            t = i / SR
            b1 = (math.sin(2.0 * math.pi * f1 * t) + 0.58 * math.sin(2.0 * math.pi * f2 * t)) * math.exp(-t * 72.0)
            t2 = t - (0.044 + vi * 0.006)
            b2 = (math.sin(2.0 * math.pi * (f1 * 1.04) * t2) + 0.5 * math.sin(2.0 * math.pi * f2 * t2)) * math.exp(-t2 * 85.0) * 0.48 if t2 > 0 else 0.0
            t3 = t - (0.082 + vi * 0.008)
            b3 = math.sin(2.0 * math.pi * (f1 * 1.08) * t3) * math.exp(-t3 * 105.0) * 0.22 if t3 > 0 else 0.0
            synth_clink[i] = b1 + b2 + b3
        real_brass = biquad(pick(bank, f"sfx_brass_{vi}", 0)[: int(0.14 * SR)], "hp", 1800.0)
        write_var("shell_clink", mix_layers([(synth_clink, 0.56, 0.0), (real_brass, 0.50, 0.0)], dur), vi, "highpass=f=1200", False, 0.78, 25.0)

    return generated


def main() -> int:
    CACHE.mkdir(parents=True, exist_ok=True)
    ffmpeg = find_ffmpeg()
    print(f"[BallisticAudio] ffmpeg={ffmpeg}", flush=True)

    # 1. Parallel download of all CC0-1.0 source files into cache with live progress
    downloaded: dict[str, Path] = {}
    done_cnt = 0
    total_cnt = len(SOURCES)
    with concurrent.futures.ThreadPoolExecutor(max_workers=6) as ex:
        futs = {ex.submit(download_cached, url, CACHE / name): name for name, url in SOURCES.items()}
        for fut in concurrent.futures.as_completed(futs):
            name = futs[fut]
            p = fut.result()
            downloaded[name] = p
            done_cnt += 1
            if done_cnt % 10 == 0 or done_cnt == total_cnt:
                print(f"[DL {done_cnt}/{total_cnt}] latest={name} ({p.stat().st_size // 1024} KB)", flush=True)
    print(f"[BallisticAudio] Cached {len(downloaded)} CC0 source files", flush=True)

    # 2. Decode & slice exact onset-locked events from each source track
    bank: dict[str, list[list[float]]] = {}
    for name in sorted(downloaded):
        p = downloaded[name]
        pcm = decode_f32_mono(ffmpeg, p)
        if name.startswith("sse_"):
            events = extract_events(pcm, dur_s=0.34, min_gap_s=0.28, thresh_ratio=0.38, pre_roll_ms=0.5, fade_out_ms=35.0)
        elif name.startswith(("sfx_", "gunlib_")):
            events = extract_events(pcm, dur_s=1.40, min_gap_s=0.30, thresh_ratio=0.14, pre_roll_ms=0.5, fade_out_ms=40.0)
        else:
            events = extract_events(pcm, dur_s=1.35, min_gap_s=0.90, thresh_ratio=0.20, pre_roll_ms=0.5, fade_out_ms=50.0)
        if not events:
            # Fallback to whole buffer shaped
            events = [shape_segment(pcm[: int(1.2 * SR)], fade_in_ms=0.5, fade_out_ms=40.0)]
        stem = name.rsplit(".", 1)[0]
        bank[stem] = events

    # 3. Synthesize + Master + Write all gunfire & bullet hit/impact WAVs
    gun_files = build_gunfire_assets(ffmpeg, bank)
    hit_files = build_impact_and_hit_assets(ffmpeg, bank)

    # 4. Update LICENSE_CC0.txt accurately (excluding any NC files)
    (AUD_OUT / "LICENSE_CC0.txt").write_text(
        "Verified CC0-1.0 / Public Domain Audio Sources:\n"
        "- The Free Firearm Sound Library by Ben Jaszczak (CC0-1.0, Master Tracks + Suppressed .300 BLK & PPQ)\n"
        "- Deases/GunLib Freesound CC0-1.0 subset (AWP by qubodup, Deagle by elliotlp, AK-47 by LeMudCrab,\n"
        "  RPG-7 by serotonin--deprived, explosion2 by IdkMrGarcia, ak47_reload, CLICK_47, Flashbang, Smoke)\n"
        "- Open Game SFX Index CC0-1.0 packs (Kenney Impact/Interface/RPG/Voiceover, Fantozzi Footsteps,\n"
        "  qubodup OGA Hits & Punches, artisticdude RPG Sound Pack, rubberduck 80 CC0 RPG SFX, 50 CC0 Sci-Fi SFX)\n"
        "- Internet Archive SSE_Library_BULLETS (CC0-1.0 Public Domain)\n",
        encoding="utf-8",
    )

    print(f"[BallisticAudio] Generated {len(gun_files)} gunfire WAVs & {len(hit_files)} impact/hit WAVs cleanly.", flush=True)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
