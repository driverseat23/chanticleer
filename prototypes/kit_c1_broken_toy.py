"""Chanticleer prototype: kit C1 "Broken toy" (cartoon trap).

First kit of the proposed Bank C, in the spirit of thasup's productions:
a trap backbone (short kick, long tuned 808, tight hats, clap-snare) with
toy sounds on top (music box, mouth pop, rubber squeak), all played back
through a cheap-toy stage that wobbles in pitch and loses resolution.
Everything is generated from oscillators and noise; no samples are used,
and the demo groove is original.

Usage: python prototypes/kit_c1_broken_toy.py [out_dir]
"""
import json
import sys
from pathlib import Path

import numpy as np
from scipy import signal

sys.path.insert(0, str(Path(__file__).parent))
from kit_a3_analog_box import SR, metrics, write_wav24  # noqa: E402

RECIPE = {
    "kick": {"seed": 3101, "start_hz": 210.0, "end_hz": 54.0, "pitch_ms": 16.0,
             "decay_ms": 80.0, "click_level": 0.5, "drive": 2.4, "length_ms": 600},
    "bass-808": {"seed": 3102, "f0_hz": 49.0, "punch": 1.6, "punch_ms": 14.0,
                 "hold_ms": 160.0, "decay_ms": 330.0, "drive": 4.5, "asymmetry": 0.3,
                 "out_lp_hz": 2600.0, "length_ms": 1900},
    "snare": {"seed": 3103, "tone_hz": 215.0, "tone_ms": 38.0, "tone_level": 0.7,
              "burst_gaps_ms": [0.0, 9.0, 19.0], "burst_ms": 5.0, "noise_ms": 75.0,
              "band_hz": [1100.0, 9500.0], "drive": 2.0, "length_ms": 500},
    "snap": {"seed": 3104, "res_hz": [1650.0, 2450.0, 3900.0], "res_q": [7.0, 9.0, 6.0],
             "burst_gaps_ms": [0.0, 5.0], "decay_ms": 26.0, "drive": 1.6, "length_ms": 250},
    "hat-closed": {"seed": 3105, "base_hz": 350.0, "decay_ms": 17.0, "hp_hz": 7600.0,
                   "noise_mix": 0.45, "length_ms": 150},
    "hat-open": {"seed": 3106, "base_hz": 350.0, "decay_ms": 120.0, "hp_hz": 7000.0,
                 "noise_mix": 0.45, "length_ms": 700},
    "toy-bell": {"seed": 3107, "f0_hz": 784.0, "ratios": [1.0, 2.76, 5.40],
                 "gains": [1.0, 0.38, 0.16], "decay_ms": [210.0, 95.0, 35.0],
                 "tick_level": 0.25, "length_ms": 1100},
    "pop": {"seed": 3108, "start_hz": 320.0, "end_hz": 1250.0, "rise_ms": 34.0,
            "decay_ms": 26.0, "breath_level": 0.12, "length_ms": 220},
    "squeak": {"seed": 3109, "low_hz": 720.0, "high_hz": 1180.0, "length_ms": 210,
               "sound_ms": 150.0, "formants_hz": [1500.0, 3100.0], "air_level": 0.12},
    # The "cheap toy" stage: weak-battery pitch wobble, then low resolution.
    # The low end stays clean: kick and 808 skip this stage.
    "toy_stage": {
        "snare": {"rate_hz": 24000, "bits": 10, "wobble_pct": 0.0, "wobble_hz": 0.0},
        "snap": {"rate_hz": 24000, "bits": 10, "wobble_pct": 0.0, "wobble_hz": 0.0},
        "toy-bell": {"rate_hz": 16000, "bits": 8, "wobble_pct": 1.1, "wobble_hz": 6.5},
        "pop": {"rate_hz": 16000, "bits": 8, "wobble_pct": 0.0, "wobble_hz": 0.0},
        "squeak": {"rate_hz": 16000, "bits": 8, "wobble_pct": 1.5, "wobble_hz": 11.0},
    },
    "drift": {"tune_pct": 0.6, "decay_pct": 5.0},
    "levels_db": {"kick": -1.0, "bass-808": -3.5, "snare": -4.0, "snap": -9.0,
                  "hat-closed": -15.0, "hat-open": -16.0, "toy-bell": -13.0,
                  "pop": -11.0, "squeak": -16.0},
    "groove": {"tempo": 136.0, "swing": 0.55, "velocity_jitter": 0.05, "seed": 31},
}
TOYS = ("toy-bell", "pop", "squeak")


def env(n, ms):
    return np.exp(-np.arange(n) / SR / (ms / 1000))


def clip(x, drive, asymmetry=0.0):
    y = np.tanh(drive * (x + asymmetry)) - np.tanh(drive * asymmetry)
    return y / np.tanh(drive)


def sine(freq):
    return np.sin(2 * np.pi * (np.cumsum(freq) - freq[0]) / SR)


def bursts(n, gaps_ms, ms, rng):
    """Several tiny noise hits close together: what makes a clap or a snap."""
    out = np.zeros(n)
    for gap in gaps_ms:
        i = int(SR * gap / 1000)
        out[i:] += rng.standard_normal(n - i) * env(n - i, ms)
    return out


def bandpass(x, lo, hi):
    return signal.sosfilt(signal.butter(2, [lo, hi], "bandpass", fs=SR, output="sos"), x)


def lowpass(x, hz, order=2):
    return signal.sosfilt(signal.butter(order, hz, "lowpass", fs=SR, output="sos"), x)


def unit(x):
    return x / np.max(np.abs(x))


def kick(p, n, tune, dec, rng):
    t = np.arange(n) / SR
    f = tune * (p["end_hz"] + (p["start_hz"] - p["end_hz"]) * np.exp(-t * 1000 / p["pitch_ms"]))
    click = lowpass(rng.standard_normal(n) * env(n, 1.8), 5000)
    return clip(sine(f) * env(n, p["decay_ms"] * dec) + p["click_level"] * click, p["drive"])


def bass_808(p, n, tune, dec, rng):
    t = np.arange(n) / SR
    f = p["f0_hz"] * tune * (1 + p["punch"] * np.exp(-t * 1000 / p["punch_ms"]))
    hold = p["hold_ms"] / 1000
    amp = np.where(t < hold, 1.0, np.exp(-(t - hold) / (p["decay_ms"] * dec / 1000)))
    amp *= np.minimum(1, t / 0.0015)
    # The saturation adds overtones, so the note still reads on laptop speakers
    x = clip(sine(f) * amp, p["drive"], p["asymmetry"])
    sos = signal.butter(1, 25, "highpass", fs=SR, output="sos")
    return lowpass(signal.sosfilt(sos, x), p["out_lp_hz"])


def snare(p, n, tune, dec, rng):
    t = np.arange(n) / SR
    tone = sine(p["tone_hz"] * tune * (1 + 0.6 * np.exp(-t / 0.008))) * env(n, p["tone_ms"] * dec)
    crack = unit(bandpass(bursts(n, p["burst_gaps_ms"], p["burst_ms"], rng), *p["band_hz"]))
    last = int(SR * p["burst_gaps_ms"][-1] / 1000)
    tail = np.zeros(n)
    tail[last:] = rng.standard_normal(n - last) * env(n - last, p["noise_ms"] * dec)
    tail = unit(bandpass(tail, *p["band_hz"]))
    return clip(0.6 * (p["tone_level"] * tone + crack + 0.7 * tail), p["drive"])


def snap(p, n, tune, dec, rng):
    src = bursts(n, p["burst_gaps_ms"], 2.0, rng)
    out = np.zeros(n)
    for f, q in zip(p["res_hz"], p["res_q"]):
        b, a = signal.iirpeak(f * tune, q, fs=SR)
        out += signal.lfilter(b, a, src)
    out += 0.12 * bandpass(rng.standard_normal(n), 1500, 6000) * env(n, p["decay_ms"] * dec)
    return clip(unit(out), p["drive"])


def hat(p, n, tune, dec, rng):
    t = np.arange(n) / SR
    # Inharmonic frequency modulation gives a small, glassy cymbal
    b = p["base_hz"] * tune
    metal = sum(np.sin(2 * np.pi * b * c * t + 2.2 * np.sin(2 * np.pi * b * m * t + rng.uniform(0, 6.28)))
                for c, m in [(17.3, 1.41), (21.9, 2.37), (26.7, 3.17)]) / 3
    src = (1 - p["noise_mix"]) * metal + p["noise_mix"] * 0.6 * rng.standard_normal(n)
    sos = signal.butter(4, p["hp_hz"], "highpass", fs=SR, output="sos")
    return signal.sosfilt(sos, src) * env(n, p["decay_ms"] * dec)


def toy_bell(p, n, tune, dec, rng):
    t = np.arange(n) / SR
    out = sum(g * np.sin(2 * np.pi * p["f0_hz"] * tune * r * t) * env(n, d * dec)
              for r, g, d in zip(p["ratios"], p["gains"], p["decay_ms"]))
    tick = bandpass(rng.standard_normal(n) * env(n, 2.0), 2000, 7000)
    return out * np.minimum(1, t / 0.0008) + p["tick_level"] * unit(tick)


def pop(p, n, tune, dec, rng):
    t = np.arange(n) / SR
    rise = np.minimum(1, t * 1000 / p["rise_ms"])
    f = tune * p["start_hz"] * (p["end_hz"] / p["start_hz"]) ** rise
    amp = np.minimum(1, t / 0.003) * np.where(
        rise < 1, 1.0, np.exp(-(t * 1000 - p["rise_ms"]) / (p["decay_ms"] * dec)))
    breath = bandpass(rng.standard_normal(n), 800, 4000) * amp
    return sine(f) * amp + p["breath_level"] * unit(breath)


def squeak(p, n, tune, dec, rng):
    t = np.arange(n) / SR
    pos = np.clip(t * 1000 / p["sound_ms"], 0, 1)
    f = tune * (p["low_hz"] + (p["high_hz"] - p["low_hz"]) * np.sin(np.pi * pos ** 0.7))
    phase = np.cumsum(f) / SR
    reed = sum(np.sin(2 * np.pi * h * phase) / h for h in range(1, 9))  # band-limited saw
    out = 0.35 * reed
    for hz in p["formants_hz"]:
        b, a = signal.iirpeak(hz, 4, fs=SR)
        out += signal.lfilter(b, a, reed)
    out += p["air_level"] * bandpass(rng.standard_normal(n), 1500, 7000)
    return out * np.sin(np.pi * pos) ** 0.6


MODELS = {"kick": kick, "bass-808": bass_808, "snare": snare, "snap": snap,
          "hat-closed": hat, "hat-open": hat, "toy-bell": toy_bell, "pop": pop,
          "squeak": squeak}


def toy_stage(x, s, rng):
    n = len(x)
    if s["wobble_pct"]:
        t = np.arange(n) / SR
        speed = 1 + s["wobble_pct"] / 100 * np.sin(
            2 * np.pi * s["wobble_hz"] * t + rng.uniform(0, 6.28))
        x = np.interp(np.cumsum(speed) - speed[0], np.arange(n), x, right=0.0)
    # Crude resampling: only half-filtered on the way down, held on the way up
    x = unit(lowpass(x, s["rate_hz"] * 0.45))
    held = x[(np.floor(np.arange(n) * s["rate_hz"] / SR) * SR / s["rate_hz"]).astype(int)]
    q = 2 ** (s["bits"] - 1)
    return lowpass(np.round(held * q) / q, min(s["rate_hz"] * 0.6, 14000), 4)


def finish(x):
    fade = int(0.01 * SR)
    x[-fade:] *= np.linspace(1, 0, fade)
    return unit(x) * 10 ** (-1 / 20)


def render_hit(model, params, seed, drift, stages=(), round_robin=0, semitones=0.0):
    """One hit. Round robin 0 is the exact recipe; the others drift a little.

    stages: (function, settings) pairs applied after the model, in order.
    """
    rng = np.random.default_rng(seed + 1000 * round_robin)
    tune = dec = 1.0
    if round_robin:
        tune += rng.normal(0, drift["tune_pct"] / 100)
        dec += rng.normal(0, drift["decay_pct"] / 100)
    n = int(SR * params["length_ms"] / 1000)
    x = model(params, n, tune * 2 ** (semitones / 12), dec, rng)
    for stage, settings in stages:
        x = stage(x, settings, rng)
    return finish(x)


def render(name, round_robin=0, semitones=0.0):
    toy = RECIPE["toy_stage"].get(name)
    return render_hit(MODELS[name], RECIPE[name], RECIPE[name]["seed"], RECIPE["drift"],
                      [(toy_stage, toy)] if toy else [], round_robin, semitones)


# An original 8-bar groove in G minor (not taken from any song).
# Per bar: sound -> [(step 0..16, velocity, semitones)]. Fractional steps are rolls.
def groove_bars():
    hats = [(s, .9 if s % 4 == 0 else .6, 0) for s in range(0, 16, 2)]
    roll = [(s, .9 if s % 4 == 0 else .6, 0) for s in range(0, 12, 2)] + \
           [(12 + i * 2 / 3, .45 + .09 * i, 0) for i in range(6)]
    a = {"kick": [(0, 1, 0), (6, .8, 0), (11, .7, 0)],
         "bass-808": [(0, 1, 0), (6, .9, 0), (11, .85, 3)],
         "snare": [(8, 1, 0)], "hat-closed": hats, "snap": [(15, .6, 0)],
         "toy-bell": [(0, .9, 0), (3, .7, 3), (6, .8, 7), (10, .7, 5), (13, .6, 3)],
         "pop": [(4, .8, 0), (14, .6, 4)]}
    b = {"kick": [(0, 1, 0), (3, .6, 0), (10, .85, 0)],
         "bass-808": [(0, 1, -4), (10, .9, -2)],
         "snare": [(8, 1, 0)], "hat-closed": roll, "snap": [(5, .5, 0)],
         "toy-bell": [(0, .9, 8), (3, .7, 7), (6, .8, 3), (11, .7, 5)],
         "pop": [(4, .8, 0), (7, .5, -3)], "squeak": [(14, .8, 0)]}
    c = {**a, "hat-open": [(14, .8, 0)],
         "hat-closed": [h for h in hats if h[0] < 14] + [(9, .4, 0), (11, .4, 0)],
         "pop": [(4, .8, 0), (5, .5, 5), (12, .7, 0)]}
    # The sudden stop: everything drops out, then the toys stumble back in
    stop = {"kick": [(0, 1, 0)], "bass-808": [(0, 1, -4)], "snare": [(14, .7, 0), (15, .9, 0)],
            "toy-bell": [(8, .8, 7), (9, .7, 5), (10, .8, 3), (11, .6, 2)],
            "squeak": [(5, 1, 0), (12, .8, 3)], "snap": [(4, .8, 0)]}
    return [a, b, c, b, a, b, c, stop]


def play(bars, skip=(), recipe=RECIPE, render_fn=render):
    """Mix a groove. skip: sounds to leave out (hats count as one: "hats")."""
    g = recipe["groove"]
    rng = np.random.default_rng(g["seed"])
    step = 60 / g["tempo"] / 4
    total = int(SR * (len(bars) * 16 * step + 1.2))
    mix = np.zeros(total)
    events = sorted((b * 16 + s, name, vel, semi) for b, bar in enumerate(bars)
                    for name, hits in bar.items() for s, vel, semi in hits)
    tracks = {}
    for pos, name, vel, semi in events:
        t = pos * step
        if pos % 2 == 1:
            t += (g["swing"] - 0.5) * 2 * step
        gain = vel * (1 + rng.normal(0, g["velocity_jitter"])) * 10 ** (recipe["levels_db"][name] / 20)
        x = render_fn(name, int(rng.integers(0, 4)), semi) * gain
        i = int(SR * t)
        # Choke groups: one 808 note at a time, closed hat cuts open hat
        group = "hats" if name.startswith("hat") else name
        track = tracks.setdefault(group, np.zeros(total))
        if group in ("hats", "bass-808"):
            f = min(int(0.005 * SR), total - i)
            track[i:i + f] *= np.linspace(1, 0, f)
            track[i + f:] = 0
        x = x[: total - i]
        track[i:i + len(x)] += x
    for group, track in tracks.items():
        if group not in skip:
            mix += track
    # Gentle bus saturation, as a finished beat would have
    return np.tanh(1.1 * mix)


def line_up(names=tuple(MODELS), render_fn=render, gap_s=0.45):
    """Every sound on its own, twice, in kit order."""
    parts = []
    for name in names:
        for k in range(2):
            parts += [render_fn(name, k), np.zeros(int(gap_s * SR))]
        parts.append(np.zeros(int(0.4 * SR)))
    return np.concatenate(parts)


def main():
    out = Path(sys.argv[1] if len(sys.argv) > 1 else "out_c1")
    out.mkdir(parents=True, exist_ok=True)
    peak = 10 ** (-1 / 20)
    report = {name: metrics(render(name)) for name in MODELS}
    full, drums = play(groove_bars()), play(groove_bars(), skip=TOYS)
    write_wav24(out / "C1 broken toy - 1 full groove 136 BPM.wav", unit(full) * peak)
    write_wav24(out / "C1 broken toy - 2 drums only.wav", unit(drums) * peak)
    write_wav24(out / "C1 broken toy - 3 each sound twice.wav", line_up())
    for i, name in enumerate(MODELS, 1):
        write_wav24(out / f"one-shot {i} {name}.wav", render(name))
    report["full groove"] = metrics(full)
    print(json.dumps(report, indent=2))


if __name__ == "__main__":
    main()
