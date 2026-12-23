"""Chanticleer prototype: kit C4 "Moon haze" (dreamy, floating trap).

Fourth kit of Bank C, in the spirit of thasup's album "23 6451": the melodic,
slightly psychedelic side. Deep round 808, soft heavy kick, airy snare,
washed-out hats, a glassy bell, a water drop and a reversed swell, all seen
through a haze stage (slow chorus and a small dark reverb made in code).
Version 2: the open hat is rebuilt with the cymbal model from kit C3.
Everything is generated from oscillators and noise; no samples are used,
and the demo groove is original.

Usage: python prototypes/kit_c4_moon_haze.py [out_dir]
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

RECIPE = {
    "kick": {"seed": 3401, "start_hz": 160.0, "end_hz": 50.0, "pitch_ms": 34.0,
             "decay_ms": 120.0, "click_level": 0.2, "drive": 2.6, "length_ms": 850},
    "bass-808": {"seed": 3402, "f0_hz": 46.25, "punch": 0.6, "punch_ms": 26.0,
                 "hold_ms": 380.0, "decay_ms": 560.0, "drive": 5.0, "asymmetry": 0.25,
                 "out_lp_hz": 2000.0, "length_ms": 3000},
    "snare": {"seed": 3403, "tone_hz": 178.0, "tone_ms": 65.0, "tone_level": 0.9,
              "burst_gaps_ms": [0.0, 13.0], "burst_ms": 9.0, "noise_ms": 120.0,
              "band_hz": [700.0, 7000.0], "drive": 1.6, "length_ms": 1300},
    "snap": {"seed": 3404, "res_hz": [1150.0, 1900.0, 3000.0], "res_q": [8.0, 9.0, 6.0],
             "burst_gaps_ms": [0.0, 7.0], "decay_ms": 34.0, "drive": 1.6, "length_ms": 900},
    "hat-closed": {"seed": 3405, "base_hz": 300.0, "decay_ms": 26.0, "hp_hz": 5600.0,
                   "noise_mix": 0.65, "length_ms": 350},
    "hat-open": {"seed": 3406, "metal_seed": 71, "modes": 480, "lo_hz": 700.0, "hi_hz": 15500.0,
                 "tilt_hz": [700, 1800, 3500, 6000, 9500, 15500],
                 "tilt_db": [-12, -6, -2, 0, 0, -4], "fade_db_s": [32, 33, 36, 42, 55, 85],
                 "spread_db": 4.5, "tick_level": 1.5, "splash_level": 0.6, "splash_ms": 22.0,
                 "wash_level": 0.55, "wash_ms": 210.0, "sizzle": 0.45, "sizzle_hz": 170.0,
                 "length_ms": 1700},
    "glass": {"seed": 3407, "f0_hz": 370.0, "mod_ratio": 3.0, "mod_index": 1.4, "mod_ms": 110.0,
              "sub_level": 0.35, "tremolo_hz": 5.2, "tremolo_depth": 0.25, "ring_ms": 420.0,
              "length_ms": 2200},
    "drop": {"seed": 3408, "start_hz": 980.0, "dip_hz": 430.0, "end_hz": 1350.0, "fall_ms": 22.0,
             "rise_ms": 45.0, "decay_ms": 30.0, "echo_ms": 142.0, "echo_gain": 0.38, "echoes": 4,
             "length_ms": 1100},
    "swell": {"seed": 3409, "band_hz": [900.0, 8000.0], "rise_ms": 720.0, "tone_hz": 370.0,
              "tone_level": 0.16, "length_ms": 800},
    # The haze: slow chorus, then a dark reverb. The low end stays dry and solid.
    "haze_stage": {
        "snare": {"chorus_mix": 0.25, "chorus_hz": 0.9, "verb_mix": 0.42, "verb_ms": 260.0, "lp_hz": 7500.0},
        "snap": {"chorus_mix": 0.2, "chorus_hz": 0.9, "verb_mix": 0.45, "verb_ms": 200.0, "lp_hz": 7500.0},
        "hat-closed": {"chorus_mix": 0.5, "chorus_hz": 1.3, "verb_mix": 0.2, "verb_ms": 60.0, "lp_hz": 10000.0},
        "hat-open": {"chorus_mix": 0.15, "chorus_hz": 0.6, "verb_mix": 0.3, "verb_ms": 260.0, "lp_hz": 11500.0},
        "glass": {"chorus_mix": 0.5, "chorus_hz": 0.7, "verb_mix": 0.4, "verb_ms": 420.0, "lp_hz": 6000.0},
        "drop": {"chorus_mix": 0.3, "chorus_hz": 0.7, "verb_mix": 0.35, "verb_ms": 220.0, "lp_hz": 6500.0},
        "swell": {"chorus_mix": 0.6, "chorus_hz": 1.1, "verb_mix": 0.2, "verb_ms": 60.0, "lp_hz": 8000.0},
    },
    "drift": {"tune_pct": 0.3, "decay_pct": 5.0},
    "levels_db": {"kick": -2.5, "bass-808": -3.5, "snare": -5.0, "snap": -11.0,
                  "hat-closed": -15.0, "hat-open": -17.0, "glass": -13.0, "drop": -13.0,
                  "swell": -15.0},
    "groove": {"tempo": 158.0, "swing": 0.53, "velocity_jitter": 0.06, "seed": 34},
}
DREAM = ("glass", "drop", "swell")


def open_hat(p, n, tune, dec, rng):
    """Two half-open cymbals: hundreds of ringing modes, plus the sizzle of
    their edges rattling against each other, calmer as the hat settles."""
    metal = cymbal(p, n, tune, dec, rng)
    rattle = np.abs(c1.lowpass(rng.standard_normal(n), p["sizzle_hz"]))
    rattle /= np.mean(rattle)
    depth = p["sizzle"] * (0.4 + 0.6 * c1.env(n, 250.0))
    return metal * (1 - depth + depth * rattle)


def glass(p, n, tune, dec, rng):
    """Glassy electric-piano bell: one sine bends another, plus a soft octave below."""
    t = np.arange(n) / SR
    f = p["f0_hz"] * tune
    index = p["mod_index"] * c1.env(n, p["mod_ms"] * dec)
    out = np.sin(2 * np.pi * f * t + index * np.sin(2 * np.pi * f * p["mod_ratio"] * t))
    out += p["sub_level"] * np.sin(np.pi * f * t)
    trem = 1 - p["tremolo_depth"] * (0.5 - 0.5 * np.cos(2 * np.pi * p["tremolo_hz"] * t))
    return out * trem * c1.env(n, p["ring_ms"] * dec) * np.minimum(1, t / 0.004)


def drop(p, n, tune, dec, rng):
    """A water drop: pitch dips, then flicks up, and repeats further and further away."""
    t = np.arange(n) * 1000 / SR
    fall = np.clip(t / p["fall_ms"], 0, 1)
    rise = np.clip((t - p["fall_ms"]) / p["rise_ms"], 0, 1)
    f = tune * p["start_hz"] * (p["dip_hz"] / p["start_hz"]) ** fall * (p["end_hz"] / p["dip_hz"]) ** rise
    one = c1.sine(f) * np.minimum(1, t / 2) * np.exp(-np.maximum(0, t - 35) / (p["decay_ms"] * dec))
    out = np.zeros(n)
    for k in range(p["echoes"] + 1):
        i = int(SR * p["echo_ms"] * k / 1000)
        if i < n:
            out[i:] += p["echo_gain"] ** k * one[: n - i]
    return out


def swell(p, n, tune, dec, rng):
    """A reversed cymbal: noise and a note that rush in and stop."""
    t = np.arange(n) * 1000 / SR
    pos = np.clip(t / p["rise_ms"], 0, 1)
    amp = pos ** 3 * np.clip((p["rise_ms"] + 25 - t) / 25, 0, 1)
    air = c1.unit(c1.bandpass(rng.standard_normal(n), *p["band_hz"]))
    dark = c1.unit(c1.bandpass(rng.standard_normal(n), p["band_hz"][0], 2500))
    note = np.sin(2 * np.pi * p["tone_hz"] * tune * t / 1000)
    return ((1 - pos) * dark + pos * air + p["tone_level"] * note) * amp


def haze_stage(x, s, rng):
    n = len(x)
    x = c1.unit(x)
    t = np.arange(n) / SR
    delay = SR * (0.011 + 0.0035 * np.sin(2 * np.pi * s["chorus_hz"] * t + rng.uniform(0, 6.28)))
    x = x + s["chorus_mix"] * np.interp(np.arange(n) - delay, np.arange(n), x, left=0.0)
    # Small dark reverb: a burst of decaying noise that starts a few ms late
    size = int(SR * min(1.6, s["verb_ms"] * 5 / 1000))
    tail = c1.lowpass(rng.standard_normal(size) * c1.env(size, s["verb_ms"]), 3800)
    tail[: int(0.006 * SR)] = 0
    wet = signal.fftconvolve(x, tail / np.sqrt(np.sum(tail ** 2)))[:n]
    return c1.lowpass(c1.clip(c1.unit(x + s["verb_mix"] * wet), 1.6), s["lp_hz"])


MODELS = {"kick": c1.kick, "bass-808": c1.bass_808, "snare": c1.snare, "snap": c1.snap,
          "hat-closed": c1.hat, "hat-open": open_hat, "glass": glass, "drop": drop, "swell": swell}


@lru_cache(maxsize=None)
def render(name, round_robin=0, semitones=0.0):
    p, haze = RECIPE[name], RECIPE["haze_stage"].get(name)
    return c1.render_hit(MODELS[name], p, p["seed"], RECIPE["drift"],
                         [(haze_stage, haze)] if haze else [], round_robin, semitones)


# An original 8-bar groove in F sharp minor (not taken from any song).
def groove_bars():
    hats = [(s, .85 if s % 4 == 0 else .55, 0) for s in range(0, 16, 2)]
    a = {"kick": [(0, 1, 0), (10, .7, 0)], "bass-808": [(0, 1, 0), (10, .8, 3)],
         "snare": [(8, 1, 0)], "hat-closed": hats, "drop": [(6, .8, 0)],
         "glass": [(0, .9, 3), (3, .7, 7), (6, .8, 10), (12, .7, 14)]}
    b = {"kick": [(0, 1, 0), (6, .7, 0), (13, .6, 0)], "bass-808": [(0, 1, -2), (13, .7, -2)],
         "snare": [(8, 1, 0)], "snap": [(14, .7, 0)],
         "hat-closed": hats[:5] + [(10 + i * 2 / 3, .4 + .1 * i, 0) for i in range(6)] + [(14, .8, 0)],
         "glass": [(0, .9, 5), (3, .7, 10), (6, .8, 14), (11, .7, 10)]}
    c = {"kick": [(0, 1, 0), (10, .7, 0)], "bass-808": [(0, 1, -4), (10, .8, -4)],
         "snare": [(8, 1, 0)], "hat-closed": [h for h in hats if h[0] < 12], "hat-open": [(12, .8, 0)],
         "drop": [(5, .7, 3), (14, .6, -2)],
         "glass": [(0, .9, 3), (3, .7, 8), (6, .8, 12), (12, .7, 15)]}
    d = {"kick": [(0, 1, 0), (3, .6, 0), (10, .7, 0)], "bass-808": [(0, 1, -2), (10, .9, 1)],
         "snare": [(8, 1, 0), (15, .4, 0)], "snap": [(4, .6, 0)], "hat-closed": hats,
         "swell": [(8.4, .9, 0)], "glass": [(0, .9, 10), (6, .8, 9), (10, .7, 5)]}
    # Weightless: the drums stop and only the haze is left
    float_ = {"kick": [(0, 1, 0)], "bass-808": [(0, 1, 0)], "drop": [(4, .8, 0), (7, .6, 5)],
              "glass": [(0, .9, 3), (3, .8, 7), (6, .8, 10), (10, .8, 14), (14, .8, 19)],
              "snap": [(8, .7, 0)]}
    return [a, b, c, d, a, b, c, float_]


def main():
    out = Path(sys.argv[1] if len(sys.argv) > 1 else "out_c4")
    out.mkdir(parents=True, exist_ok=True)
    peak = 10 ** (-1 / 20)
    report = {name: metrics(render(name)) for name in MODELS}
    full = c1.play(groove_bars(), (), RECIPE, render)
    drums = c1.play(groove_bars(), DREAM, RECIPE, render)
    write_wav24(out / "C4 moon haze - 1 full groove 158 BPM.wav", c1.unit(full) * peak)
    write_wav24(out / "C4 moon haze - 2 drums only.wav", c1.unit(drums) * peak)
    write_wav24(out / "C4 moon haze - 3 each sound twice.wav", c1.line_up(tuple(MODELS), render))
    for i, name in enumerate(MODELS, 1):
        write_wav24(out / f"one-shot {i} {name}.wav", render(name))
    report["full groove"] = metrics(full)
    print(json.dumps(report, indent=2))


if __name__ == "__main__":
    main()
