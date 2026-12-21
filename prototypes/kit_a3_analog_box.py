"""Chanticleer prototype: kit A3 "Cheap analog box".

Analog-style drum synthesis in the spirit of early-80s budget drum boxes.
Every sound is generated from oscillators and noise; no samples are used.
Renders 48 kHz / 24-bit WAV one-shots plus a short demo loop.
"""
import json
import sys
import wave
from pathlib import Path

import numpy as np
from scipy import signal

SR = 48000
OUT = Path(sys.argv[1] if len(sys.argv) > 1 else "out")

# Recipes: the parameters that define each sound (recipe format draft v0).
RECIPES = {
    "kick": {
        "model": "analog_kick", "seed": 1,
        "pitch_start_hz": 150.0, "pitch_end_hz": 52.0, "pitch_decay_ms": 18.0,
        "amp_decay_ms": 120.0, "click_level": 0.35, "drive": 1.6, "length_ms": 700,
    },
    "snare": {
        "model": "analog_snare", "seed": 2,
        "tone_hz": [185.0, 330.0], "tone_decay_ms": 55.0, "tone_level": 0.55,
        "noise_hp_hz": 1500.0, "noise_lp_hz": 7500.0, "noise_decay_ms": 90.0,
        "noise_level": 0.9, "drive": 1.3, "length_ms": 550,
    },
    "rim": {
        "model": "analog_rim", "seed": 3,
        "res_hz": [520.0, 1720.0], "res_q": [12.0, 18.0], "decay_ms": 28.0,
        "drive": 2.0, "length_ms": 200,
    },
    "hat_closed": {
        "model": "analog_hat", "seed": 4,
        "hp_hz": 7200.0, "decay_ms": 38.0, "metal_mix": 0.35, "length_ms": 200,
    },
    "hat_open": {
        "model": "analog_hat", "seed": 5,
        "hp_hz": 6800.0, "decay_ms": 280.0, "metal_mix": 0.35, "length_ms": 1600,
    },
}


def env_exp(n, decay_ms):
    t = np.arange(n) / SR
    return np.exp(-t / (decay_ms / 1000.0))


def soft_clip(x, drive):
    return np.tanh(drive * x) / np.tanh(drive)


def hiss(n, rng, level=10 ** (-72 / 20)):
    """Very low analog noise floor, so sounds don't fall to digital silence."""
    return rng.standard_normal(n) * level


def analog_kick(p, rng):
    n = int(SR * p["length_ms"] / 1000)
    t = np.arange(n) / SR
    f = p["pitch_end_hz"] + (p["pitch_start_hz"] - p["pitch_end_hz"]) * np.exp(
        -t / (p["pitch_decay_ms"] / 1000))
    phase = 2 * np.pi * np.cumsum(f) / SR
    body = np.sin(phase) * env_exp(n, p["amp_decay_ms"])
    click = rng.standard_normal(n) * env_exp(n, 1.5)
    b, a = signal.butter(2, 2500, "lowpass", fs=SR)
    click = signal.lfilter(b, a, click) * p["click_level"]
    return soft_clip(body + click, p["drive"])


def analog_snare(p, rng):
    n = int(SR * p["length_ms"] / 1000)
    t = np.arange(n) / SR
    tone = sum(np.sin(2 * np.pi * f * t) for f in p["tone_hz"]) / len(p["tone_hz"])
    tone *= env_exp(n, p["tone_decay_ms"]) * p["tone_level"]
    noise = rng.standard_normal(n)
    sos = signal.butter(2, [p["noise_hp_hz"], p["noise_lp_hz"]], "bandpass", fs=SR, output="sos")
    noise = signal.sosfilt(sos, noise) * env_exp(n, p["noise_decay_ms"]) * p["noise_level"]
    return soft_clip(tone + noise, p["drive"])


def analog_rim(p, rng):
    n = int(SR * p["length_ms"] / 1000)
    impulse = np.zeros(n)
    impulse[0] = 1.0
    out = np.zeros(n)
    for f, q in zip(p["res_hz"], p["res_q"]):
        b, a = signal.iirpeak(f, q, fs=SR)
        out += signal.lfilter(b, a, impulse)
    out *= env_exp(n, p["decay_ms"])
    out /= np.max(np.abs(out))
    return soft_clip(out, p["drive"])


def analog_hat(p, rng):
    n = int(SR * p["length_ms"] / 1000)
    t = np.arange(n) / SR
    noise = rng.standard_normal(n)
    # Six detuned square waves give the metallic edge of analog hats.
    freqs = [205.3, 304.4, 369.6, 522.7, 540.0, 800.0]
    metal = sum(signal.square(2 * np.pi * f * t + rng.uniform(0, 6.28)) for f in freqs) / 6
    src = (1 - p["metal_mix"]) * noise + p["metal_mix"] * metal
    sos = signal.butter(4, p["hp_hz"], "highpass", fs=SR, output="sos")
    out = signal.sosfilt(sos, src) * env_exp(n, p["decay_ms"])
    attack = np.minimum(1.0, np.arange(n) / (0.0005 * SR))
    return out * attack


MODELS = {"analog_kick": analog_kick, "analog_snare": analog_snare,
          "analog_rim": analog_rim, "analog_hat": analog_hat}


def render(name):
    p = RECIPES[name]
    rng = np.random.default_rng(p["seed"])
    x = MODELS[p["model"]](p, rng)
    x = x + hiss(len(x), rng)
    fade = int(0.005 * SR)
    x[-fade:] *= np.linspace(1, 0, fade)
    return x / np.max(np.abs(x)) * 10 ** (-1 / 20)  # peak at -1 dBFS


def write_wav24(path, x):
    x = np.clip(x, -1, 1)
    ints = (x * (2 ** 23 - 1)).astype("<i4")
    raw = ints.view(np.uint8).reshape(-1, 4)[:, :3].tobytes()
    with wave.open(str(path), "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(3)
        w.setframerate(SR)
        w.writeframes(raw)


def metrics(x):
    peak_db = 20 * np.log10(np.max(np.abs(x)))
    win = int(0.005 * SR)
    frames = len(x) // win
    rms = np.sqrt(np.mean(x[: frames * win].reshape(frames, win) ** 2, axis=1))
    rms_db = 20 * np.log10(rms / rms.max() + 1e-12)
    above = np.where(rms_db > -40)[0]
    decay_ms = (above[-1] + 1) * 5 if len(above) else 0
    tail_db = float(rms_db[-2])
    spec = np.abs(np.fft.rfft(x))
    freqs = np.fft.rfftfreq(len(x), 1 / SR)
    centroid = float(np.sum(freqs * spec) / np.sum(spec))
    return {"peak_dbfs": round(float(peak_db), 1), "decay_to_-40dB_ms": int(decay_ms),
            "level_at_end_db": round(tail_db, 1), "spectral_centroid_hz": round(centroid),
            "length_ms": int(len(x) / SR * 1000)}


def demo_loop(sounds, bpm=132, bars=4):
    """An original 4-bar post-punk groove (not taken from any song)."""
    step = 60 / bpm / 4  # 16th note
    total = int(SR * (bars * 16 * step + 1.0))
    mix = np.zeros(total)
    # 16 steps per bar; velocity 0..1
    pattern = {
        "kick":       [1, 0, 0, 0, 0, 0, 0, .7, 1, 0, 0, 0, 0, 0, 0, 0],
        "snare":      [0, 0, 0, 0, 1, 0, 0, 0, 0, 0, 0, 0, 1, 0, 0, 0],
        "hat_closed": [.9, 0, .5, 0, .9, 0, .5, 0, .9, 0, .5, 0, .9, 0, .5, 0],
        "rim":        [0, 0, 0, 0, 0, 0, 0, 0, 0, 0, .6, 0, 0, 0, 0, .5],
    }
    levels = {"kick": 1.0, "snare": 0.8, "hat_closed": 0.35, "rim": 0.45, "hat_open": 0.35}
    rng = np.random.default_rng(7)
    for bar in range(bars):
        for i in range(16):
            for name, row in pattern.items():
                vel = row[i]
                if bar == 3 and name == "hat_closed" and i == 14:
                    continue
                if vel:
                    pos = int(SR * ((bar * 16 + i) * step))
                    s = sounds[name] * vel * levels[name] * rng.uniform(0.93, 1.0)
                    mix[pos:pos + len(s)] += s[: total - pos]
        if bar == 1:
            pos = int(SR * ((bar * 16 + 9) * step))  # extra kick push in bar 2
            s = sounds["kick"] * 0.6
            mix[pos:pos + len(s)] += s[: total - pos]
    # Open hat on the last offbeat of bar 4
    pos = int(SR * ((3 * 16 + 14) * step))
    s = sounds["hat_open"] * levels["hat_open"]
    mix[pos:pos + len(s)] += s[: total - pos]
    return mix / np.max(np.abs(mix)) * 10 ** (-1 / 20)


if __name__ == "__main__":
    OUT.mkdir(parents=True, exist_ok=True)
    sounds = {name: render(name) for name in RECIPES}
    report = {}
    for i, (name, x) in enumerate(sounds.items(), 1):
        fname = f"A3 analog box - {i} {name.replace('_', ' ')}.wav"
        write_wav24(OUT / fname, x)
        report[name] = metrics(x)
    write_wav24(OUT / "A3 analog box - demo loop 132 BPM.wav", demo_loop(sounds))
    (OUT / "kit_a3_recipes.json").write_text(json.dumps(RECIPES, indent=2))
    print(json.dumps(report, indent=2))
