"""Chanticleer prototype: kit A3 "Grey cathedral" (slow, vast goth drums).

Replaces the first A3 (a cheap analog box), which Matteo judged really bad.
In the spirit of The Cure's album "Disintegration": a real-sounding drum kit
played slowly, with huge toms and snare through a gated reverb, a long dark
hall behind everything, wide cymbals and wind chimes.
Everything is generated from oscillators and noise; no samples are used,
and the demo groove is original.

Usage: python prototypes/kit_a3_grey_cathedral.py [out_dir]
"""
import json
import sys
from functools import lru_cache
from pathlib import Path

import numpy as np
from scipy import signal

sys.path.insert(0, str(Path(__file__).parent))
import kit_c1_broken_toy as c1  # noqa: E402
from kit_a3_analog_box import SR, metrics, write_wav24  # noqa: E402
from kit_c3_crooked_swing import cymbal  # noqa: E402


def tom(seed, f0, fade, length):
    """The four toms are one design, tuned down and ringing longer as they grow."""
    return {"seed": seed, "head_seed": seed, "f0_hz": f0, "glide": 0.27, "glide_ms": 62.0,
            "fade_db_s": fade, "ratios": [1.0, 1.52, 2.05, 2.62], "gains_db": [0, -9, -13, -17],
            "overtone_fade": 2.6, "skin_modes": 90, "skin_db": -15.0, "skin_top_hz": 5200.0,
            "skin_fade_db_s": [70, 240], "stick_level": 0.42, "stick_ms": 2.2,
            "stick_hz": [1100.0, 9000.0], "length_ms": length}


RECIPE = {
    "kick": {"seed": 131, "head_seed": 131, "f0_hz": 54.0, "glide": 0.55, "glide_ms": 22.0,
             "fade_db_s": 85.0, "ratios": [1.0, 1.75, 2.6], "gains_db": [0, -7, -15],
             "overtone_fade": 1.7, "skin_modes": 70, "skin_db": -26.0, "skin_top_hz": 5000.0,
             "skin_fade_db_s": [110, 260], "stick_level": 0.5, "stick_ms": 3.0,
             "stick_hz": [1800.0, 6000.0], "length_ms": 1500},
    "snare": {"seed": 132, "head_seed": 132, "f0_hz": 186.0, "glide": 0.12, "glide_ms": 18.0,
              "fade_db_s": 130.0, "ratios": [1.0, 1.79, 2.3, 2.95], "gains_db": [0, -6, -10, -13],
              "overtone_fade": 1.1, "skin_modes": 90, "skin_db": -13.0, "skin_top_hz": 6000.0,
              "skin_fade_db_s": [110, 230], "stick_level": 0.6, "stick_ms": 1.8,
              "stick_hz": [1500.0, 9000.0], "wire_level": 0.62, "wire_hold_ms": 55.0,
              "wire_ms": 62.0, "wire_hz": [1700.0, 10500.0], "length_ms": 2600},
    "tom-1": tom(133, 158.0, 42.0, 2800),
    "tom-2": tom(134, 124.0, 38.0, 2800),
    "tom-3": tom(135, 96.0, 34.0, 3000),
    "tom-floor": tom(136, 69.0, 30.0, 3200),
    "hat-closed": {"seed": 137, "metal_seed": 81, "modes": 320, "lo_hz": 350.0, "hi_hz": 15500.0,
                   "tilt_hz": [350, 1000, 2600, 5000, 9000, 15500],
                   "tilt_db": [-17, -19, -11, -5, 0, -4],
                   "fade_db_s": [110, 130, 140, 150, 170, 220], "spread_db": 4.0,
                   "tick_level": 1.4, "splash_level": 0.5, "splash_ms": 9.0,
                   "wash_level": 0.4, "wash_ms": 42.0, "length_ms": 700},
    "hat-open": {"seed": 138, "metal_seed": 81, "modes": 480, "lo_hz": 350.0, "hi_hz": 15500.0,
                 "tilt_hz": [350, 1000, 2600, 5000, 9000, 15500],
                 "tilt_db": [-15, -14, -7, -2, 0, -4],
                 "fade_db_s": [26, 28, 32, 36, 46, 75], "spread_db": 4.5,
                 "tick_level": 1.2, "splash_level": 0.5, "splash_ms": 20.0,
                 "wash_level": 0.5, "wash_ms": 230.0, "length_ms": 2000},
    "ride": {"seed": 139, "metal_seed": 82, "modes": 560, "lo_hz": 300.0, "hi_hz": 14000.0,
             "tilt_hz": [300, 500, 1000, 2200, 3600, 5500, 8000, 14000],
             "tilt_db": [-5, -1, -4, -3, -1, -3, -2, -7],
             "fade_db_s": [15, 13, 12, 13, 16, 28, 45, 85], "spread_db": 6.0,
             "tick_level": 6.0, "splash_level": 1.4, "splash_ms": 16.0,
             "wash_level": 0.12, "wash_ms": 260.0, "length_ms": 3200},
    "crash": {"seed": 140, "metal_seed": 83, "modes": 760, "lo_hz": 260.0, "hi_hz": 15000.0,
              "tilt_hz": [260, 700, 1600, 3500, 6500, 10000, 15000],
              "tilt_db": [-9, -6, -5, 0, 0, -3, -9], "fade_db_s": [19, 19, 17, 22, 28, 40, 70],
              "bloom_ms": [2, 4, 12, 26, 32, 36, 40], "spread_db": 5.0,
              "strike_level": 0.6, "wash_level": 0.35, "wash_ms": 420.0, "length_ms": 4200},
    "chimes": {"seed": 141, "metal_seed": 84, "bars": 26, "lo_hz": 1900.0, "hi_hz": 6800.0,
               "strikes": 34, "spread_ms": 1700.0, "fade_db_s": 19.0, "overtone_db": -13.0,
               "length_ms": 5200},
    # The "gated hall" stage. gate: a dense burst of reverb that is cut off sharply;
    # hall: a long dark space behind it. crush: squashed copy mixed under, for weight.
    "hall_stage": {
        "kick": {"gate_mix": 0.16, "gate_ms": 190.0, "hall_mix": 0.05, "hall_s": 1.7, "crush": 0.35, "drive": 1.6, "lp_hz": 9000.0},
        "snare": {"gate_mix": 0.52, "gate_ms": 330.0, "hall_mix": 0.17, "hall_s": 2.4, "crush": 0.55, "drive": 1.7, "lp_hz": 10000.0},
        "tom-1": {"gate_mix": 0.50, "gate_ms": 400.0, "hall_mix": 0.15, "hall_s": 2.6, "crush": 0.5, "drive": 1.7, "lp_hz": 8500.0},
        "tom-2": {"gate_mix": 0.50, "gate_ms": 420.0, "hall_mix": 0.15, "hall_s": 2.6, "crush": 0.5, "drive": 1.7, "lp_hz": 8500.0},
        "tom-3": {"gate_mix": 0.48, "gate_ms": 440.0, "hall_mix": 0.14, "hall_s": 2.6, "crush": 0.5, "drive": 1.7, "lp_hz": 8500.0},
        "tom-floor": {"gate_mix": 0.45, "gate_ms": 460.0, "hall_mix": 0.13, "hall_s": 2.6, "crush": 0.5, "drive": 1.7, "lp_hz": 8500.0},
        "hat-closed": {"gate_mix": 0.08, "gate_ms": 120.0, "hall_mix": 0.07, "hall_s": 1.4, "crush": 0.0, "drive": 1.1, "lp_hz": 13000.0},
        "hat-open": {"gate_mix": 0.08, "gate_ms": 200.0, "hall_mix": 0.10, "hall_s": 1.8, "crush": 0.0, "drive": 1.1, "lp_hz": 13000.0},
        "ride": {"gate_mix": 0.06, "gate_ms": 200.0, "hall_mix": 0.12, "hall_s": 2.2, "crush": 0.0, "drive": 1.1, "lp_hz": 12000.0},
        "crash": {"gate_mix": 0.06, "gate_ms": 250.0, "hall_mix": 0.16, "hall_s": 2.8, "crush": 0.0, "drive": 1.2, "lp_hz": 12500.0},
        "chimes": {"gate_mix": 0.0, "gate_ms": 200.0, "hall_mix": 0.35, "hall_s": 3.2, "crush": 0.0, "drive": 1.0, "lp_hz": 11000.0},
    },
    "drift": {"tune_pct": 0.25, "decay_pct": 5.0},
    "levels_db": {"kick": -2.0, "snare": -3.0, "tom-1": -4.0, "tom-2": -4.0, "tom-3": -3.5,
                  "tom-floor": -3.0, "hat-closed": -13.5, "hat-open": -15.0, "ride": -12.0,
                  "crash": -8.0, "chimes": -15.0},
    "groove": {"tempo": 84.0, "swing": 0.5, "velocity_jitter": 0.05, "seed": 38},
}
CYMBALS = ("ride", "crash", "chimes", "hats")


def fading(level_db, rate_db_s, t):
    return np.exp((level_db - rate_db_s * t) * np.log(10) / 20)


def drum(p, n, tune, dec, rng):
    """A drum head hit with a stick. The blow stretches the skin, so the note starts
    sharp and sinks to pitch; a few strong tones carry the note while dozens of
    small ones give the slap of the skin and die almost at once."""
    t = np.arange(n) / SR
    skin = np.random.default_rng(p["head_seed"])  # the same drum on every hit
    bend = 1 + p["glide"] * np.exp(-t * 1000 / p["glide_ms"])
    turns = 2 * np.pi * np.cumsum(bend) / SR
    f0 = p["f0_hz"] * tune
    out = np.zeros(n)
    for i, (ratio, db) in enumerate(zip(p["ratios"], p["gains_db"])):
        rate = p["fade_db_s"] / dec * (1 if i == 0 else p["overtone_fade"] * (1 + 0.25 * i))
        # Real heads drop quickly at first, then hang on
        ring = 0.72 * fading(db, 1.35 * rate, t) + 0.28 * fading(db, 0.6 * rate, t)
        out += ring * np.sin(f0 * ratio * turns + (0 if i == 0 else rng.uniform(0, 1.2)))
    freqs = skin.uniform(f0 * 2.8, p["skin_top_hz"], p["skin_modes"])
    span = (freqs - freqs.min()) / np.ptp(freqs)
    rates = np.interp(span, [0, 1], p["skin_fade_db_s"]) * skin.uniform(0.7, 1.3, len(freqs)) / dec
    levels = p["skin_db"] - 9 * span + skin.normal(0, 3, len(freqs)) + rng.normal(0, 1.5, len(freqs))
    slap = np.zeros(n)
    short = min(n, int(0.8 * SR))
    for f, rate, db in zip(freqs, rates, levels):
        slap[:short] += fading(db, rate, t[:short]) * np.sin(f * turns[:short] + rng.uniform(0, 6.28))
    stick = c1.unit(c1.bandpass(rng.standard_normal(n) * c1.env(n, p["stick_ms"]), *p["stick_hz"]))
    return (out + 0.5 * slap) * np.minimum(1, t / 0.0007) + p["stick_level"] * stick


def snare(p, n, tune, dec, rng):
    """The drum above, plus steel wires that are thrown off the bottom head and
    slap back: they start a moment late, stay loud, then settle."""
    t = np.arange(n) * 1000 / SR
    body = drum(p, n, tune, dec, rng)
    hold = p["wire_hold_ms"]
    amp = np.clip((t - 1.0) / 3.0, 0, 1) * np.where(
        t < hold, 1 - 0.35 * t / hold, 0.65 * np.exp(-(t - hold) / (p["wire_ms"] * dec)))
    rattle = np.abs(c1.lowpass(rng.standard_normal(n), 420))
    wires = c1.bandpass(rng.standard_normal(n), *p["wire_hz"]) * (0.5 + 0.5 * rattle / np.mean(rattle))
    return c1.unit(body) + p["wire_level"] * amp * wires / np.std(wires) * 0.33


def crash(p, n, tune, dec, rng):
    """A big cymbal hit on the edge: the low clang speaks first and the shimmer
    blooms a few hundredths of a second later, as the bronze starts to boil."""
    metal = np.random.default_rng(p["metal_seed"])
    count, t = p["modes"], np.arange(n) / SR
    freqs = metal.uniform(p["lo_hz"], p["hi_hz"], count)
    level = np.interp(freqs, p["tilt_hz"], p["tilt_db"]) + metal.normal(0, p["spread_db"], count) \
        + rng.normal(0, 1.5, count)
    rates = np.interp(freqs, p["tilt_hz"], p["fade_db_s"]) * metal.uniform(0.65, 1.4, count) / dec
    bloom = np.interp(freqs, p["tilt_hz"], p["bloom_ms"]) / 1000
    out = np.zeros(n)
    for f, db, rate, b in zip(freqs, level, rates, bloom):
        out += np.sin(2 * np.pi * f * tune * t + rng.uniform(0, 6.28)) \
            * (np.exp((db - rate * t) * np.log(10) / 20) * (1 - 0.85 * np.exp(-t / b)))
    out /= np.std(out[: int(0.15 * SR)])
    noise = c1.bandpass(rng.standard_normal(n), 2500, 13000)
    wash = noise / np.std(noise) * (1 - np.exp(-t / 0.03)) * c1.env(n, p["wash_ms"] * dec)
    strike = c1.unit(c1.bandpass(rng.standard_normal(n) * c1.env(n, 4.0), 700, 7000))
    return (out + p["wash_level"] * wash + 4 * p["strike_level"] * strike) * np.minimum(1, t / 0.0006)


def chimes(p, n, tune, dec, rng):
    """Small metal tubes knocking together in the wind: random tubes, random gaps,
    each a pair of almost equal tones so that it shimmers."""
    metal = np.random.default_rng(p["metal_seed"])
    tubes = np.exp(np.linspace(np.log(p["lo_hz"]), np.log(p["hi_hz"]), p["bars"])) \
        * metal.uniform(0.985, 1.015, p["bars"]) * tune
    split = metal.uniform(0.6, 2.4, p["bars"])
    out = np.zeros(n)
    # A gust: knocks crowd together early, then thin out
    times = np.sort(p["spread_ms"] * rng.random(p["strikes"]) ** 1.5) / 1000
    for when in times:
        k, i = int(rng.integers(p["bars"])), int(when * SR)
        t = np.arange(n - i) / SR
        f, hit = tubes[k], rng.uniform(0.25, 1.0)
        rate = p["fade_db_s"] / dec * (0.7 + 0.6 * f / 4000)
        tone = np.sin(2 * np.pi * f * t) + 0.7 * np.sin(2 * np.pi * (f + split[k]) * t + 1.0)
        out[i:] += hit * np.minimum(1, t / 0.0005) * tone * fading(0, rate, t)
        if 2.76 * f < 15000:
            out[i:] += hit * np.sin(2 * np.pi * 2.76 * f * t) * fading(p["overtone_db"] + 5, 3 * rate, t)
    return out


@lru_cache(maxsize=None)
def gate_response(gate_ms):
    rng = np.random.default_rng(9001)  # the same room for every drum
    n = int(SR * (gate_ms + 60) / 1000)
    t = np.arange(n) * 1000 / SR
    ir = c1.bandpass(rng.standard_normal(n), 160, 6500)
    ir *= np.clip((t - 6) / 14, 0, 1) * 10 ** (-9 * t / gate_ms / 20)
    ir *= np.clip((gate_ms + 45 - t) / 45, 0, 1) ** 1.5
    return ir / np.sqrt(np.sum(ir ** 2))


@lru_cache(maxsize=None)
def hall_response(seconds):
    """A long hall. The treble is swallowed by air and stone sooner than the rest."""
    rng = np.random.default_rng(9002)
    n = int(SR * seconds * 1.1)
    t = np.arange(n) / SR
    ir = np.zeros(n)
    for lo, hi, gain, share in [(130, 500, 0.9, 1.0), (500, 2000, 1.0, 0.9), (2000, 6500, 0.55, 0.5)]:
        band = c1.bandpass(rng.standard_normal(n), lo, hi)
        ir += gain * band / np.std(band) * 10 ** (-3 * t / (seconds * share))
    ir *= np.clip((t - 0.028) / 0.05, 0, 1)
    return ir / np.sqrt(np.sum(ir ** 2))


def hall_stage(x, s, rng):
    n = len(x)
    x = c1.unit(x)
    if s["crush"]:
        # Parallel compression: a flattened copy underneath brings up the body and the room
        level = np.sqrt(signal.lfilter([1 - np.exp(-1 / (0.012 * SR))], [1, -np.exp(-1 / (0.012 * SR))], x ** 2))
        flat = x / (level + 0.06)
        x = x + s["crush"] * 0.35 * flat / np.max(np.abs(flat))
    wet = s["hall_mix"] * signal.fftconvolve(x, hall_response(s["hall_s"]))[:n]
    if s["gate_mix"]:
        wet += s["gate_mix"] * signal.fftconvolve(x, gate_response(s["gate_ms"]))[:n]
    y = c1.clip(c1.unit(x + wet), s["drive"])
    sos = signal.butter(2, 32, "highpass", fs=SR, output="sos")
    y = c1.lowpass(signal.sosfilt(sos, y), s["lp_hz"])
    end = int(0.25 * n)  # let the last of the hall sink away smoothly
    y[-end:] *= np.linspace(1, 0, end) ** 1.5
    return y


MODELS = {"kick": drum, "snare": snare, "tom-1": drum, "tom-2": drum, "tom-3": drum,
          "tom-floor": drum, "hat-closed": cymbal, "hat-open": cymbal, "ride": cymbal,
          "crash": crash, "chimes": chimes}


@lru_cache(maxsize=None)
def render(name, round_robin=0, semitones=0.0):
    p = RECIPE[name]
    return c1.render_hit(MODELS[name], p, p["seed"], RECIPE["drift"],
                         [(hall_stage, RECIPE["hall_stage"][name])], round_robin, semitones)


# An original 8-bar groove (not taken from any song).
def groove_bars():
    hats = [(s, .85 if s % 4 == 0 else .55, 0) for s in range(0, 16, 2)]
    ride = [(s, .9 if s % 4 == 0 else .6, 0) for s in range(0, 16, 2)]
    a = {"kick": [(0, 1, 0), (7, .7, 0), (8, .9, 0)], "snare": [(4, 1, 0), (12, 1, 0)],
         "hat-closed": hats}
    a2 = {**a, "hat-closed": hats[:7], "hat-open": [(14, .8, 0)], "tom-floor": [(10, .7, 0), (14, .8, 0)]}
    # The tom-led half: the backbeat stays, the toms roll around it
    b = {"kick": [(0, 1, 0), (8, .9, 0)], "snare": [(4, 1, 0), (12, 1, 0)], "ride": ride,
         "tom-1": [(2, .7, 0), (10, .7, 0)], "tom-2": [(3, .75, 0), (11, .7, 0)],
         "tom-floor": [(6, .85, 0), (7, .7, 0), (14, .9, 0), (15, .75, 0)]}
    fill = {"kick": [(0, 1, 0), (8, .9, 0)], "snare": [(4, 1, 0)], "ride": ride[:4],
            "tom-1": [(8, .9, 0), (9, .7, 0)], "tom-2": [(10, .9, 0), (11, .7, 0)],
            "tom-3": [(12, .95, 0), (13, .8, 0)], "tom-floor": [(14, 1, 0), (15, .9, 0)]}
    first = {**a, "chimes": [(0, .9, 0)], "crash": [(0, .8, 0)]}
    return [first, a2, a, fill, {**b, "crash": [(0, 1, 0)]}, b, b, fill,
            {"kick": [(0, 1, 0)], "crash": [(0, 1, 0)], "tom-floor": [(0, .8, 0)],
             "chimes": [(3, .9, 0)]}]


def play_with_tail(bars, skip=()):
    # c1.play leaves 1.2 s after the last bar, which is a whole empty bar here
    return c1.play(bars, skip, RECIPE, render)


def main():
    out = Path(sys.argv[1] if len(sys.argv) > 1 else "out_a3")
    out.mkdir(parents=True, exist_ok=True)
    peak = 10 ** (-1 / 20)
    report = {name: metrics(render(name)) for name in MODELS}
    full, dry = play_with_tail(groove_bars()), play_with_tail(groove_bars(), CYMBALS)
    write_wav24(out / "A3 grey cathedral - 1 full groove 84 BPM.wav", c1.unit(full) * peak)
    write_wav24(out / "A3 grey cathedral - 2 drums without cymbals.wav", c1.unit(dry) * peak)
    write_wav24(out / "A3 grey cathedral - 3 each sound twice.wav", c1.line_up(tuple(MODELS), render))
    for i, name in enumerate(MODELS, 1):
        write_wav24(out / f"one-shot {i} {name}.wav", render(name))
    report["full groove"] = metrics(full)
    print(json.dumps(report, indent=2))


if __name__ == "__main__":
    main()
