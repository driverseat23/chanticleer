"""Chanticleer prototype: kit C2 "Soft bounce" (warm, melodic trap).

Second kit of Bank C, in the spirit of thasup's album "23 6451": where C1 is
brittle and toy-like, C2 is round, warm and fat. A heavy kick, a growling 808,
finger snaps with a full-bodied clap on the backbeat, dark hats and a shaker, plus a muted
nylon string and a knuckle knock on a guitar body, all pushed into warm tape.
Version 2: Matteo found version 1 warm but too polite, so every sound got more
body (100 to 400 Hz) and more saturation, with the top end kept dark.
Everything is generated from oscillators and noise; no samples are used,
and the demo groove is original.

Usage: python prototypes/kit_c2_soft_bounce.py [out_dir]
"""
import json
import sys
from pathlib import Path

import numpy as np
from scipy import signal

sys.path.insert(0, str(Path(__file__).parent))
import kit_c1_broken_toy as c1  # noqa: E402
from kit_a3_analog_box import SR, metrics, write_wav24  # noqa: E402

RECIPE = {
    "kick": {"seed": 3201, "start_hz": 190.0, "end_hz": 55.0, "pitch_ms": 30.0,
             "decay_ms": 115.0, "click_level": 0.3, "drive": 3.2, "length_ms": 850},
    "bass-808": {"seed": 3202, "f0_hz": 55.0, "punch": 0.7, "punch_ms": 20.0,
                 "hold_ms": 220.0, "decay_ms": 420.0, "drive": 5.0, "asymmetry": 0.2,
                 "out_lp_hz": 2400.0, "length_ms": 2300},
    "clap": {"seed": 3203, "burst_gaps_ms": [0.0, 11.0, 23.0], "burst_ms": 6.0,
             "tail_ms": 95.0, "band_hz": [480.0, 4800.0], "body_hz": 185.0, "body_ms": 60.0,
             "body_level": 0.9, "length_ms": 650},
    "snap": {"seed": 3204, "res_hz": [980.0, 1700.0, 2700.0], "res_q": [8.0, 9.0, 6.0],
             "burst_gaps_ms": [0.0, 6.0], "decay_ms": 32.0, "drive": 2.2, "length_ms": 280},
    "hat-closed": {"seed": 3205, "base_hz": 265.0, "decay_ms": 24.0, "hp_hz": 5200.0,
                   "noise_mix": 0.7, "length_ms": 200},
    "hat-open": {"seed": 3206, "base_hz": 265.0, "decay_ms": 150.0, "hp_hz": 4800.0,
                 "noise_mix": 0.7, "length_ms": 900},
    "shaker": {"seed": 3207, "band_hz": [3500.0, 9000.0], "swell_ms": 28.0,
               "decay_ms": 22.0, "grains_per_s": 2600.0, "length_ms": 220},
    "nylon": {"seed": 3208, "f0_hz": 220.0, "ring_ms": 190.0, "softness": 0.22,
              "pluck_lp_hz": 2600.0, "pluck_point": 0.18, "body_hz": [105.0, 205.0, 390.0],
              "body_level": 0.9, "double_cents": 9.0, "length_ms": 1100},
    "knock": {"seed": 3209, "modes_hz": [118.0, 212.0, 335.0, 560.0],
              "gains": [1.0, 0.8, 0.45, 0.25], "decay_ms": [80.0, 52.0, 30.0, 16.0],
              "tap_level": 0.35, "length_ms": 400},
    # Warm tape on everything: thickens the body and keeps the top dark
    "tape_stage": {
        "kick": {"drive": 1.8, "lp_hz": 7000.0}, "bass-808": {"drive": 1.6, "lp_hz": 5000.0},
        "clap": {"drive": 2.6, "lp_hz": 7000.0}, "snap": {"drive": 2.0, "lp_hz": 7500.0},
        "hat-closed": {"drive": 1.8, "lp_hz": 9500.0}, "hat-open": {"drive": 1.8, "lp_hz": 9500.0},
        "shaker": {"drive": 1.6, "lp_hz": 9000.0}, "nylon": {"drive": 2.6, "lp_hz": 5500.0},
        "knock": {"drive": 2.8, "lp_hz": 5500.0},
    },
    "drift": {"tune_pct": 0.35, "decay_pct": 6.0},
    "levels_db": {"kick": -2.0, "bass-808": -4.0, "clap": -6.0, "snap": -8.0,
                  "hat-closed": -15.0, "hat-open": -16.5, "shaker": -17.0, "nylon": -8.5,
                  "knock": -8.0},
    "groove": {"tempo": 126.0, "swing": 0.58, "velocity_jitter": 0.07, "seed": 32},
}
MELODIC = ("nylon", "knock", "shaker")


def clap(p, n, tune, dec, rng):
    x = c1.bursts(n, p["burst_gaps_ms"], p["burst_ms"], rng)
    last = int(SR * p["burst_gaps_ms"][-1] / 1000)
    x[last:] += 0.5 * rng.standard_normal(n - last) * c1.env(n - last, p["tail_ms"] * dec)
    # A short low drum tone under the hands gives the clap its chest
    f = p["body_hz"] * tune * (1 + 0.5 * np.exp(-np.arange(n) / SR / 0.010))
    body = c1.sine(f) * c1.env(n, p["body_ms"] * dec)
    return c1.unit(c1.bandpass(x, *p["band_hz"])) + p["body_level"] * body


def shaker(p, n, tune, dec, rng):
    """Beads: many tiny random clicks, swelling as the hand moves."""
    t = np.arange(n) * 1000 / SR
    beads = rng.standard_normal(n) * (rng.random(n) < p["grains_per_s"] / SR)
    amp = np.where(t < p["swell_ms"], (t / p["swell_ms"]) ** 1.5,
                   np.exp(-(t - p["swell_ms"]) / (p["decay_ms"] * dec)))
    return c1.unit(c1.bandpass(beads, *p["band_hz"]) * amp)


def plucked_string(p, n, tune, dec, rng):
    """A plucked string (a delay loop that loses a little treble on every
    round trip), muted by the palm."""
    period = SR / (p["f0_hz"] * tune)
    whole = int(period - 1)
    frac = period - 1 - whole
    # Pluck: a burst of filtered noise, one period long, notched by the pluck point
    burst = np.zeros(n)
    burst[: whole + 1] = rng.standard_normal(whole + 1)
    burst = c1.lowpass(burst, p["pluck_lp_hz"])
    gap = max(1, int(period * p["pluck_point"]))
    burst[gap:] -= 0.9 * burst[:-gap].copy()
    # Loop filter: three-tap treble loss, then a fractional delay to stay in tune
    s = p["softness"]
    loop = np.convolve([s, 1 - 2 * s, s], [1 - frac, frac])
    loop *= np.exp(-period / SR / (p["ring_ms"] * dec / 1000))
    a = np.zeros(whole + len(loop))
    a[0] = 1.0
    a[whole:] -= loop
    return c1.unit(signal.lfilter([1.0], a, burst))


def nylon(p, n, tune, dec, rng):
    """Two strings a hair apart in pitch, ringing through a guitar body."""
    spread = 2 ** (p["double_cents"] / 2400)
    string = c1.unit(plucked_string(p, n, tune * spread, dec, rng)
                     + plucked_string(p, n, tune / spread, dec, rng))
    body = np.zeros(n)
    for hz in p["body_hz"]:
        b, a = signal.iirpeak(hz, 5, fs=SR)
        body += signal.lfilter(b, a, string)
    return c1.unit(string + p["body_level"] * c1.unit(body))


def knock(p, n, tune, dec, rng):
    t = np.arange(n) / SR
    out = sum(g * np.sin(2 * np.pi * f * tune * t) * c1.env(n, d * dec)
              for f, g, d in zip(p["modes_hz"], p["gains"], p["decay_ms"]))
    tap = c1.lowpass(rng.standard_normal(n) * c1.env(n, 2.5), 2500)
    return c1.unit(out) + p["tap_level"] * c1.unit(tap)


def tape_stage(x, s, rng):
    return c1.lowpass(c1.clip(c1.unit(x), s["drive"]), s["lp_hz"])


MODELS = {"kick": c1.kick, "bass-808": c1.bass_808, "clap": clap, "snap": c1.snap,
          "hat-closed": c1.hat, "hat-open": c1.hat, "shaker": shaker, "nylon": nylon,
          "knock": knock}


def render(name, round_robin=0, semitones=0.0):
    p = RECIPE[name]
    return c1.render_hit(MODELS[name], p, p["seed"], RECIPE["drift"],
                         [(tape_stage, RECIPE["tape_stage"][name])], round_robin, semitones)


# An original 8-bar groove in A major (not taken from any song).
def groove_bars():
    hats = [(s, .85 if s % 4 == 2 else .55, 0) for s in range(0, 16, 2)]
    shake = [(s, .8 if s % 4 == 2 else .45, 0) for s in range(16)]
    back = {"snap": [(8, 1, 0)], "clap": [(8, .8, 0)]}
    a = {**back, "kick": [(0, 1, 0), (7, .7, 0)],
         "bass-808": [(0, 1, 0), (7, .8, 0), (12, .8, 4)],
         "hat-closed": hats, "shaker": shake, "knock": [(11, .6, 0)],
         "nylon": [(0, .9, 4), (2, .6, 7), (5, .8, 11), (10, .8, 7), (13, .6, 4)]}
    b = {**back, "kick": [(0, 1, 0), (6, .6, 0), (10, .8, 0)],
         "bass-808": [(0, 1, 4), (10, .85, 2)],
         "hat-closed": hats[:6] + [(12, .5, 0), (12 + 2 / 3, .6, 0), (12 + 4 / 3, .7, 0), (14, .8, 0)],
         "shaker": shake, "knock": [(3, .5, 0), (15, .6, 2)],
         "nylon": [(0, .9, 4), (3, .7, 8), (6, .8, 11), (11, .7, 14)]}
    c = {**back, "kick": [(0, 1, 0), (7, .7, 0), (13, .6, 0)],
         "bass-808": [(0, 1, 5), (7, .8, 5), (13, .8, 9)],
         "hat-closed": [h for h in hats if h[0] != 14], "hat-open": [(14, .8, 0)],
         "shaker": shake, "knock": [(11, .6, 0)],
         "nylon": [(0, .9, 9), (2, .6, 12), (5, .8, 16), (10, .8, 12), (13, .6, 9)]}
    d = {**back, "kick": [(0, 1, 0), (10, .8, 0)],
         "bass-808": [(0, 1, 5), (10, .85, -1)],
         "hat-closed": hats, "shaker": shake, "knock": [(3, .5, 0), (14, .7, 0), (15, .5, 2)],
         "nylon": [(0, .9, 8), (3, .7, 12), (6, .8, 14), (11, .7, 11)]}
    # Last bar: the beat drops away and the string finishes on its own
    end = {"kick": [(0, 1, 0)], "bass-808": [(0, 1, 0)], "snap": [(8, .8, 0), (12, .6, 0)],
           "nylon": [(0, .9, 4), (3, .8, 7), (6, .8, 11), (10, .8, 14), (14, .9, 12)],
           "knock": [(11, .5, 0), (13, .6, 2)]}
    return [a, b, c, d, a, b, c, end]


def main():
    out = Path(sys.argv[1] if len(sys.argv) > 1 else "out_c2")
    out.mkdir(parents=True, exist_ok=True)
    peak = 10 ** (-1 / 20)
    report = {name: metrics(render(name)) for name in MODELS}
    full = c1.play(groove_bars(), (), RECIPE, render)
    drums = c1.play(groove_bars(), MELODIC, RECIPE, render)
    write_wav24(out / "C2 soft bounce - 1 full groove 126 BPM.wav", c1.unit(full) * peak)
    write_wav24(out / "C2 soft bounce - 2 drums only.wav", c1.unit(drums) * peak)
    write_wav24(out / "C2 soft bounce - 3 each sound twice.wav", c1.line_up(tuple(MODELS), render))
    for i, name in enumerate(MODELS, 1):
        write_wav24(out / f"one-shot {i} {name}.wav", render(name))
    report["full groove"] = metrics(full)
    print(json.dumps(report, indent=2))


if __name__ == "__main__":
    main()
