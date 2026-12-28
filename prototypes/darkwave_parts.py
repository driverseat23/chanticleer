"""Shared parts for the darkwave kits A1, A2 and A4: a snare with an electronic
layer, and the three rooms (close mics only, a big live room, a small bright one).
The kit player and the other instruments come from triphop_parts.

Everything is generated from oscillators and noise; no samples are used.
"""
import sys
from functools import lru_cache
from pathlib import Path

import numpy as np
from scipy import signal

sys.path.insert(0, str(Path(__file__).parent))
import kit_a3_grey_cathedral as a3n  # noqa: E402
import kit_c1_broken_toy as c1  # noqa: E402
from kit_a3_analog_box import SR  # noqa: E402
from kit_c3_crooked_swing import equaliser  # noqa: E402
from triphop_parts import MODELS, Kit, follow_level, highpass, sink  # noqa: E402,F401


def layered_snare(p, n, tune, dec, rng):
    """The wired snare drum with an 80s electronic snare played along underneath:
    a tone that falls fast plus a bright burst of noise."""
    t = np.arange(n) / SR
    live = c1.unit(a3n.snare(p, n, tune, dec, rng))
    fall = p["synth_hz"] * tune * (1 + 1.1 * np.exp(-t / 0.014))
    tone = np.sin(2 * np.pi * np.cumsum(fall) / SR) * c1.env(n, p["synth_ms"] * dec)
    noise = c1.unit(c1.bandpass(rng.standard_normal(n), *p["synth_noise_hz"]) * c1.env(n, 1.3 * p["synth_ms"] * dec))
    return live + p["synth_level"] * c1.unit(0.7 * tone + noise) * np.minimum(1, t / 0.0005)


MODELS["layered_snare"] = layered_snare


@lru_cache(maxsize=None)
def room_response(kind, seconds):
    """How a room answers a single click. All three are generated in code:
    wood: a small wooden booth; hall: a big live room with hard walls;
    plate: a hanging steel sheet, dense and bright from the first moment."""
    seed, lo, hi, wait, build, taps = {
        "wood": (9101, 200, 7000, 0.002, 0.003, [(3.1, .5), (5.3, -.4), (7.9, .3)]),
        "hall": (9102, 45, 7500, 0.012, 0.018, [(13.0, .6), (19.7, -.5), (27.1, .45), (36.4, -.35), (47.9, .3)]),
        "plate": (9103, 280, 10000, 0.001, 0.004, [])}[kind]
    rng = np.random.default_rng(seed)
    n = int(SR * seconds * 1.1)
    t = np.arange(n) / SR
    ir = np.zeros(n)
    edges = np.geomspace(lo, hi, 5)
    for i, (a, b) in enumerate(zip(edges, edges[1:])):
        band = c1.bandpass(rng.standard_normal(n), a, b)
        ir += band / np.std(band) * 10 ** (-3 * t / (seconds * (1.0, 1.0, 0.8, 0.55)[i]))
    ir *= np.clip((t - wait) / build, 0, 1)
    size = np.max(np.abs(ir))
    for ms, g in taps:
        ir[int(SR * ms / 1000)] += 3 * g * size
    return ir / np.sqrt(np.sum(ir ** 2))


def wash(x, kind, seconds):
    return signal.fftconvolve(x, room_response(kind, seconds))[: len(x)]


def crushed(x, amount):
    """A flattened copy, to be mixed under the original (parallel compression)."""
    level = follow_level(x, 1.5, 60.0)
    return c1.unit(x * (0.08 / np.maximum(level, 0.08)) ** amount)


def close_stage(x, s, rng):
    """Microphones almost touching the drums, in a room padded until it is silent:
    a boxy cut in the middle, some attack, tape saturation, and the ring damped."""
    n = len(x)
    x = c1.unit(x)
    x = x + s["crush"] * crushed(x, 0.7)
    x = equaliser(x, [[s["low_hz"], 0.9, s["low_db"]], [420, 1.0, -4.0], [3800, 0.9, s["attack_db"]]])
    x = x / np.max(np.abs(x)) + s["booth_mix"] * wash(c1.unit(x), "wood", 0.16)
    x = c1.lowpass(highpass(c1.clip(c1.unit(x), s["drive"], 0.06), 24), s["lp_hz"])
    t = np.arange(n) * 1000 / SR
    return sink(x * np.where(t < s["damp_ms"], 1.0, np.exp(-(t - s["damp_ms"]) / (0.35 * s["damp_ms"]))))


def live_room_stage(x, s, rng):
    """All the screens taken away: far microphones hear a big hard room, and a
    compressor crushes them until the room roars. Optional slow flanger."""
    n = len(x)
    x = c1.unit(x)
    far = crushed(c1.unit(wash(x, "hall", s["room_s"])), s["squash"])
    x = x + s["crush"] * crushed(x, 0.6) + s["room_mix"] * far
    if s["flange_mix"]:
        t = np.arange(n) / SR
        delay = SR * (0.0032 + 0.0026 * np.sin(2 * np.pi * s["flange_hz"] * t + rng.uniform(0, 6.28)))
        x = x + s["flange_mix"] * np.interp(np.arange(n) - delay, np.arange(n), x, left=0.0)
    return sink(c1.lowpass(highpass(c1.clip(c1.unit(x), s["drive"], 0.05), 24), s["lp_hz"]), 0.3)


def bright_room_stage(x, s, rng):
    """A tight, bright band recording: close mics, a small room, and steel-plate
    reverb where a drum asks for it."""
    x = c1.unit(x)
    x = x + s["crush"] * crushed(x, 0.65)
    y = x + s["booth_mix"] * wash(x, "wood", 0.32)
    if s["plate_mix"]:
        y = y + s["plate_mix"] * highpass(wash(x, "plate", s["plate_s"]), 220)
    y = equaliser(c1.unit(y), [[90, 0.9, s["low_db"]], [4500, 0.8, s["attack_db"]]])
    return sink(c1.lowpass(highpass(c1.clip(c1.unit(y), s["drive"], 0.04), 24), s["lp_hz"]))
