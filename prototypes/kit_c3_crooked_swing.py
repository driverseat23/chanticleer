"""Chanticleer prototype: kit C3 "Crooked swing" (chopped cartoon jazz).

Third kit of Bank C, in the spirit of thasup's album "23 6451": a small jazz
drum kit, a saloon piano and a muted trumpet, chopped up as if cut out of an
old record, with a fat walking 808 underneath.
Version 2: Matteo found the first trumpet, ride and piano cheap. All three were
rebuilt from how the real instruments work (see each function) and now play
through an "old record" stage with a small room instead of the harsh chop.
Everything is generated from oscillators and noise; no samples are used,
and the demo groove is original.

Usage: python prototypes/kit_c3_crooked_swing.py [out_dir]
"""
import json
import sys
from functools import lru_cache
from pathlib import Path

import numpy as np
from scipy import signal

sys.path.insert(0, str(Path(__file__).parent))
import kit_b1_dusty_break as b1  # noqa: E402
import kit_c1_broken_toy as c1  # noqa: E402
from kit_a3_analog_box import SR, metrics, write_wav24  # noqa: E402

RECIPE = {
    "kick": {"seed": 3301, "f0": 64.0, "decay_ms": 130.0, "pitch_bend": 0.35, "beater_ms": 4.0,
             "mode_gain": [1.0, 0.4, 0.22, 0.12, 0.08, 0.05, 0.03, 0.02], "length_ms": 700},
    "bass-808": {"seed": 3302, "f0_hz": 55.0, "punch": 0.9, "punch_ms": 16.0,
                 "hold_ms": 170.0, "decay_ms": 280.0, "drive": 5.0, "asymmetry": 0.25,
                 "out_lp_hz": 2200.0, "length_ms": 1500},
    "snare": {"seed": 3303, "f0": 205.0, "decay_ms": 75.0, "wires_level": 1.7,
              "wires_decay_ms": 95.0, "dull_lp_hz": 7500.0,
              "mode_gain": [1.0, 0.65, 0.45, 0.35, 0.25, 0.2, 0.15, 0.1], "length_ms": 550},
    "brush": {"seed": 3304, "band_hz": [1300.0, 7500.0], "swell_ms": 75.0, "decay_ms": 45.0,
              "length_ms": 380},
    "stick": {"seed": 3305, "modes_hz": [480.0, 1130.0, 1790.0, 2950.0],
              "gains": [0.8, 1.0, 0.5, 0.25], "decay_ms": [22.0, 16.0, 10.0, 6.0],
              "tap_level": 0.4, "length_ms": 250},
    # Cymbals: tilt_db is the loudness of the metal at each tilt_hz, fade_db_s how
    # fast it dies there (real cymbals lose their treble first)
    "hat-pedal": {"seed": 3306, "metal_seed": 61, "modes": 260, "lo_hz": 900.0, "hi_hz": 14000.0,
                  "tilt_hz": [900, 2500, 5000, 9000, 14000], "tilt_db": [-8, -4, 0, 1, -6],
                  "fade_db_s": [150, 160, 180, 220, 300], "spread_db": 4.0,
                  "tick_level": 1.5, "splash_level": 0.5, "splash_ms": 14.0, "wash_level": 0.25, "wash_ms": 45.0,
                  "length_ms": 400},
    "ride": {"seed": 3307, "metal_seed": 62, "modes": 520, "lo_hz": 280.0, "hi_hz": 14000.0,
             "tilt_hz": [280, 500, 1000, 2200, 3600, 5500, 8000, 14000],
             "tilt_db": [-4, 0, -4, -3, -1, -3, -2, -7],
             "fade_db_s": [16, 14, 13, 14, 17, 30, 48, 90], "spread_db": 6.5,
             "tick_level": 6.0, "splash_level": 1.6, "splash_ms": 16.0, "wash_level": 0.10, "wash_ms": 220.0,
             "length_ms": 2600},
    "piano": {"seed": 3308, "f0_hz": 220.0, "partials": 26, "stiffness": 0.00042,
              "string_cents": [-4.5, 0.6, 5.0], "strike_point": 0.118, "hammer_hz": 1900.0,
              "fade_db_s": 7.5, "treble_fade": 0.13, "after_db": -11.0,
              "board_level": 0.30, "board_ms": 48.0, "key_ms": 330.0, "damper_ms": 45.0,
              "length_ms": 800},
    "wah": {"seed": 3309, "f0_hz": 440.0, "bright_hz": 5600.0, "attack_ms": 22.0,
            "sound_ms": 330.0, "release_ms": 55.0, "scoop_cents": 130.0, "scoop_ms": 26.0,
            "vibrato_hz": 5.6, "vibrato_cents": 22.0, "fall_cents": 70.0, "breath_level": 0.10,
            # [centre Hz, Q, gain dB]: the buzzing mute, and the hand opening over it
            "mute_shape": [[1650, 1.0, -15], [3100, 2.5, 9], [5600, 2.0, 8], [8200, 2.5, 6]],
            "open_shape": [[1250, 1.1, 11], [2500, 1.6, 5], [6500, 0.8, -9]],
            "length_ms": 750},
    # The "chop" stage: saturate, drop to an old sampler's resolution, cut the end short
    "chop_stage": {
        "kick": {"drive": 2.6, "rate_hz": 26000, "bits": 12, "gate_ms": 230.0, "lp_hz": 7000.0},
        "snare": {"drive": 2.4, "rate_hz": 26000, "bits": 12, "gate_ms": 190.0, "lp_hz": 9500.0},
        "brush": {"drive": 1.6, "rate_hz": 26000, "bits": 12, "gate_ms": 260.0, "lp_hz": 9000.0},
        "stick": {"drive": 1.8, "rate_hz": 26000, "bits": 12, "gate_ms": 120.0, "lp_hz": 9000.0},
    },
    # The "old record" stage: a small room, gentle saturation, softened treble
    "record_stage": {
        "hat-pedal": {"room_mix": 0.10, "room_ms": 60.0, "drive": 1.1, "lp_hz": 11000.0},
        "ride": {"room_mix": 0.12, "room_ms": 90.0, "drive": 1.1, "lp_hz": 11000.0},
        "piano": {"room_mix": 0.22, "room_ms": 90.0, "drive": 1.5, "lp_hz": 7500.0},
        "wah": {"room_mix": 0.26, "room_ms": 110.0, "drive": 2.2, "lp_hz": 9000.0},
    },
    "drift": {"tune_pct": 0.4, "decay_pct": 6.0},
    "levels_db": {"kick": -2.0, "bass-808": -4.0, "snare": -5.0, "brush": -14.0, "stick": -10.0,
                  "hat-pedal": -13.0, "ride": -11.5, "piano": -11.0, "wah": -10.5},
    "groove": {"tempo": 98.0, "swing": 0.65, "velocity_jitter": 0.08, "seed": 33},
}
BAND = ("piano", "wah")


def fit(x, n):
    return np.concatenate([x, np.zeros(max(0, n - len(x)))])[:n]


def jazz_kick(p, n, tune, dec, rng):
    q = {**p, "f0": p["f0"] * tune, "decay_ms": p["decay_ms"] * dec}
    return c1.unit(fit(b1.modal_drum(q, 1.0, rng), n))


def jazz_snare(p, n, tune, dec, rng):
    q = {**p, "f0": p["f0"] * tune, "decay_ms": p["decay_ms"] * dec}
    return c1.unit(fit(b1.snare(q, 1.0, rng), n))


def brush(p, n, tune, dec, rng):
    """Wire brushes sliding over the drum head: noise that swells and fades."""
    t = np.arange(n) * 1000 / SR
    amp = np.where(t < p["swell_ms"], np.sin(np.pi / 2 * t / p["swell_ms"]) ** 2,
                   np.exp(-(t - p["swell_ms"]) / (p["decay_ms"] * dec)))
    grain = 0.6 + 0.4 * c1.unit(c1.lowpass(rng.standard_normal(n), 60))
    return c1.unit(c1.bandpass(rng.standard_normal(n), *p["band_hz"]) * amp * grain)


def stick(p, n, tune, dec, rng):
    t = np.arange(n) / SR
    out = sum(g * np.sin(2 * np.pi * f * tune * t) * c1.env(n, d * dec)
              for f, g, d in zip(p["modes_hz"], p["gains"], p["decay_ms"]))
    tap = c1.bandpass(rng.standard_normal(n) * c1.env(n, 1.5), 900, 6000)
    return c1.unit(out) + p["tap_level"] * c1.unit(tap)


def cymbal(p, n, tune, dec, rng):
    """Bronze. A cymbal rings in hundreds of modes, evenly spread in frequency.
    Some ring much louder than others (the "ping"), the treble dies first, and
    the stick itself adds a very short "tick"."""
    metal = np.random.default_rng(p["metal_seed"])  # the same cymbal on every hit
    count = p["modes"]
    freqs = np.sort(metal.uniform(p["lo_hz"], p["hi_hz"], count))
    # The stick never lands on the same spot, so each hit balances the modes anew
    level = np.interp(freqs, p["tilt_hz"], p["tilt_db"]) \
        + metal.normal(0, p["spread_db"], count) + rng.normal(0, 1.5, count)
    fade = np.interp(freqs, p["tilt_hz"], p["fade_db_s"]) * metal.uniform(0.65, 1.4, count) / dec
    phase = rng.uniform(0, 2 * np.pi, count)
    t = np.arange(n) / SR
    out = np.zeros(n)
    for f, db, rate, ph in zip(freqs * tune, level, fade, phase):
        out += np.sin(2 * np.pi * f * t + ph) * np.exp((db - rate * t) * np.log(10) / 20)
    out /= np.sqrt(np.sum(10 ** (level / 10)))
    splash = c1.bandpass(rng.standard_normal(n), 3000, 14000) * c1.env(n, p["splash_ms"])
    wash = c1.bandpass(rng.standard_normal(n), 2500, 10000) * c1.env(n, p["wash_ms"] * dec)
    tick = c1.unit(c1.bandpass(rng.standard_normal(n) * c1.env(n, 1.6), 1800, 9000))
    out = out + p["splash_level"] * splash + p["wash_level"] * wash
    return (out / np.std(out[: int(0.05 * SR)]) + p["tick_level"] * tick) * np.minimum(1, t / 0.0004)


def piano(p, n, tune, dec, rng):
    """A tired upright. Three stiff strings per note, not quite in tune with each
    other, struck near one end by a felt hammer; the note drops quickly at first
    and then sings on; the wooden soundboard thumps; a damper ends the note."""
    t = np.arange(n) / SR
    out = np.zeros(n)
    for cents in p["string_cents"]:
        f0 = p["f0_hz"] * tune * 2 ** ((cents + rng.normal(0, 0.3)) / 1200)
        for h in range(1, p["partials"] + 1):
            f = f0 * h * np.sqrt(1 + p["stiffness"] * h * h)
            if f > 12000:
                break
            strike = abs(np.sin(np.pi * h * p["strike_point"])) + 0.03
            felt = 1 / (1 + (f / p["hammer_hz"]) ** 3.4)
            rate = p["fade_db_s"] * (1 + p["treble_fade"] * h) / dec
            early = np.exp(-2.6 * rate * t * np.log(10) / 20)
            late = 10 ** (p["after_db"] / 20) * np.exp(-0.5 * rate * t * np.log(10) / 20)
            out += strike * felt * h ** -0.25 * (early + late) * np.sin(2 * np.pi * f * t)
    # Soundboard and key: wooden modes shaken by the blow
    board = np.zeros(n)
    for f in np.random.default_rng(88).uniform(70, 1400, 60):
        board += np.sin(2 * np.pi * f * t + rng.uniform(0, 6.28)) \
            * c1.env(n, p["board_ms"] * (300 / (f + 150)) ** 0.5) / (1 + f / 500)
    out = c1.unit(out) + p["board_level"] * c1.unit(board)
    key = p["key_ms"] / 1000
    damper = np.where(t < key, 1.0, np.exp(-(t - key) / (p["damper_ms"] / 1000)))
    return out * damper * np.minimum(1, t / 0.0006)


def equaliser(x, shape):
    """Boosts and cuts around the given centres (standard peaking filters)."""
    for hz, q, db in shape:
        a_ = 10 ** (db / 40)
        w = 2 * np.pi * hz / SR
        alpha = np.sin(w) / (2 * q)
        b = np.array([1 + alpha * a_, -2 * np.cos(w), 1 - alpha * a_])
        a = np.array([1 + alpha / a_, -2 * np.cos(w), 1 - alpha / a_])
        x = signal.lfilter(b / a[0], a / a[0], x)
    return x


def wah(p, n, tune, dec, rng):
    """Muted trumpet. The lips let through one puff of air per cycle; the harder
    they are blown, the sharper the puff and the brighter the tone. The note is
    scooped up to pitch, wavers a little, and a hand opens and closes the mute."""
    t = np.arange(n) * 1000 / SR
    long = p["sound_ms"] * dec
    pos = np.clip(t / long, 0, 1)

    def drift(hz):
        return c1.unit(c1.lowpass(rng.standard_normal(n), hz))

    blow = np.clip(t / p["attack_ms"], 0, 1) ** 1.4 * (0.82 + 0.18 * np.sin(np.pi * pos))
    blow *= np.where(t < long, 1.0, np.exp(-(t - long) / (p["release_ms"] / 3)))
    blow *= 1 + 0.04 * drift(18)
    cents = -p["scoop_cents"] * np.exp(-t / p["scoop_ms"]) + 5 * drift(9) + 3 * drift(45)
    cents += p["vibrato_cents"] * np.clip((t - 130) / 150, 0, 1) \
        * np.sin(2 * np.pi * p["vibrato_hz"] * t / 1000)
    cents -= p["fall_cents"] * np.clip((t - 0.85 * long) / (0.4 * long), 0, 1) ** 1.5
    f = p["f0_hz"] * tune * 2 ** (cents / 1200)
    phase = 2 * np.pi * np.cumsum(f) / SR
    sharp = (p["bright_hz"] * (0.25 + 0.75 * np.clip(blow, 0, 1.1)) / f) ** 2
    puff = np.exp(sharp * (np.cos(phase + 0.35 * np.sin(phase)) - 1)) * sharp ** 0.25
    hiss = c1.bandpass(rng.standard_normal(n), 1500, 8000)
    chiff = 1 + 2.5 * np.exp(-t / 12)
    air = (puff / np.max(puff) + p["breath_level"] * hiss * chiff * (0.3 + puff / np.max(puff))) * blow
    air = signal.sosfilt(signal.butter(1, 260, "highpass", fs=SR, output="sos"), air)
    closed, opened = equaliser(air, p["mute_shape"]), equaliser(air, p["open_shape"])
    closed, opened = closed / np.std(closed), opened / np.std(opened)
    hand = np.sin(np.pi * np.clip(pos * 1.15 - 0.05, 0, 1)) ** 1.5
    return closed * (1 - 0.7 * hand) + opened * hand


def record_stage(x, s, rng):
    n = len(x)
    size = int(SR * s["room_ms"] * 5 / 1000)
    room = c1.lowpass(rng.standard_normal(size) * c1.env(size, s["room_ms"]), 4500)
    room[: int(0.004 * SR)] = 0
    for ms, g in [(5.3, 0.5), (8.9, -0.4), (13.7, 0.35), (19.1, -0.25)]:
        room[int(SR * ms / 1000)] += g * np.max(np.abs(room)) * 3
    wet = signal.fftconvolve(x, room / np.sqrt(np.sum(room ** 2)))[:n]
    x = c1.clip(c1.unit(x + s["room_mix"] * wet), s["drive"])
    sos = signal.butter(2, 70, "highpass", fs=SR, output="sos")
    return c1.lowpass(signal.sosfilt(sos, x), s["lp_hz"])


def chop_stage(x, s, rng):
    n = len(x)
    x = c1.clip(c1.unit(x), s["drive"])
    held = c1.unit(x)[(np.floor(np.arange(n) * s["rate_hz"] / SR) * SR / s["rate_hz"]).astype(int)]
    q = 2 ** (s["bits"] - 1)
    x = c1.lowpass(np.round(held * q) / q, s["lp_hz"], 4)
    gate, fade = int(SR * s["gate_ms"] / 1000), int(0.012 * SR)
    shape = np.zeros(n)
    shape[:gate] = 1
    end = min(fade, n - gate)
    shape[gate:gate + end] = np.linspace(1, 0, fade)[:end]
    return x * shape


MODELS = {"kick": jazz_kick, "bass-808": c1.bass_808, "snare": jazz_snare, "brush": brush,
          "stick": stick, "hat-pedal": cymbal, "ride": cymbal, "piano": piano, "wah": wah}


@lru_cache(maxsize=None)
def render(name, round_robin=0, semitones=0.0):
    p = RECIPE[name]
    stages = [(stage, RECIPE[key][name]) for key, stage in
              (("chop_stage", chop_stage), ("record_stage", record_stage)) if name in RECIPE[key]]
    return c1.render_hit(MODELS[name], p, p["seed"], RECIPE["drift"], stages, round_robin, semitones)


# An original 8-bar groove in A minor (not taken from any song).
def groove_bars():
    ride = [(s, v, 0) for s, v in [(0, .8), (4, 1), (7, .6), (8, .8), (12, 1), (15, .6)]]
    pedal = [(4, .8, 0), (12, .8, 0)]
    chord = lambda s, v, *notes: [(s, v, x) for x in notes]  # noqa: E731
    a = {"kick": [(0, 1, 0), (7, .7, 0), (10, .8, 0)], "snare": [(4, 1, 0), (12, 1, 0), (15, .3, 0)],
         "ride": ride, "hat-pedal": pedal, "brush": [(2, .7, 0), (10, .7, 0)],
         "bass-808": [(0, 1, 0), (4, .8, 3), (8, .9, 5), (12, .8, 6)],
         "piano": chord(3, .8, 0, 3, 7) + chord(7, .6, 0, 3, 9), "stick": [(9, .6, 0)]}
    b = {"kick": [(0, 1, 0), (6, .7, 0), (11, .7, 0)], "snare": [(4, 1, 0), (9, .3, 0), (12, 1, 0)],
         "ride": ride, "hat-pedal": pedal, "brush": [(6, .7, 0)],
         "bass-808": [(0, 1, 7), (4, .8, 5), (8, .9, 3), (12, .8, -2)],
         "piano": chord(2, .7, 2, 5, 8) + chord(11, .8, 0, 3, 9),
         "wah": [(6, .9, 3), (7, .7, 2), (10, .9, 0)], "stick": [(14, .6, 0), (15, .5, 0)]}
    # The needle gets stuck: one chop repeats, then everything falls back in place
    c = {"kick": [(0, 1, 0), (3, .9, 0), (6, .9, 0), (10, .8, 0)],
         "snare": [(1, .7, 0), (4, .8, 0), (7, .8, 0), (12, 1, 0)],
         "ride": ride[3:], "hat-pedal": pedal,
         "bass-808": [(0, 1, 5), (3, .9, 5), (6, .9, 5), (10, .9, 4), (13, .8, 2)],
         "piano": chord(0, .8, 0, 5, 9) + chord(3, .8, 0, 5, 9) + chord(6, .8, 0, 5, 9),
         "wah": [(11, .8, 7), (14, .9, 5)]}
    end = {"kick": [(0, 1, 0), (10, .9, 0)], "snare": [(4, .9, 0), (6, .4, 0), (7, .6, 0), (10, .9, 0)],
           "bass-808": [(0, 1, 7), (4, .9, 2), (10, 1, 0)], "ride": [(0, .8, 0), (10, .9, 0)],
           "stick": [(8, .7, 0), (9, .6, 0)], "piano": chord(10, .9, 0, 3, 7, 12),
           "wah": [(2, .9, 7), (4, .9, 6), (6, .9, 5), (12, 1, 0)]}
    return [a, b, a, c, a, b, c, end]


def main():
    out = Path(sys.argv[1] if len(sys.argv) > 1 else "out_c3")
    out.mkdir(parents=True, exist_ok=True)
    peak = 10 ** (-1 / 20)
    report = {name: metrics(render(name)) for name in MODELS}
    full = c1.play(groove_bars(), (), RECIPE, render)
    drums = c1.play(groove_bars(), BAND, RECIPE, render)
    write_wav24(out / "C3 crooked swing - 1 full groove 98 BPM.wav", c1.unit(full) * peak)
    write_wav24(out / "C3 crooked swing - 2 drums and bass only.wav", c1.unit(drums) * peak)
    write_wav24(out / "C3 crooked swing - 3 each sound twice.wav", c1.line_up(tuple(MODELS), render))
    for i, name in enumerate(MODELS, 1):
        write_wav24(out / f"one-shot {i} {name}.wav", render(name))
    report["full groove"] = metrics(full)
    print(json.dumps(report, indent=2))


if __name__ == "__main__":
    main()
