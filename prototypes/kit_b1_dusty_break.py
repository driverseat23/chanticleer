"""Chanticleer prototype: kit B1 "Dusty break" (trip-hop).

Acoustic drums made with modal synthesis, played by a "virtual drummer"
(swing, ghost notes, laid-back snare, small timing and velocity drift),
then run through the same steps that gave mid-90s trip-hop its texture:
room, tape, a simulated vinyl pressing with wow, flutter, crackle and
wear, then a sampler that slows the break down and reduces it to
12-bit / 26 kHz. No recordings or third-party samples are used.
"""
import json
import sys
from pathlib import Path

import numpy as np
from scipy import signal

sys.path.insert(0, str(Path(__file__).parent))
from kit_a3_analog_box import SR, metrics, write_wav24  # noqa: E402

OUT = Path(sys.argv[1] if len(sys.argv) > 1 else "out_b1")

MEMBRANE = [1.0, 1.59, 2.14, 2.30, 2.65, 2.92, 3.16, 3.50]  # circular membrane mode ratios

RECIPE = {
    "kick": {"f0": 56.0, "decay_ms": 180.0, "pitch_bend": 0.10, "beater_ms": 3.0,
             "mode_gain": [1.0, 0.35, 0.18, 0.1, 0.06, 0.04, 0.03, 0.02]},
    "snare": {"f0": 188.0, "decay_ms": 110.0, "wires_level": 2.4, "wires_decay_ms": 150.0,
              "dull_lp_hz": 6000.0,
              "mode_gain": [1.0, 0.6, 0.45, 0.35, 0.25, 0.2, 0.15, 0.1]},
    "hat": {"partials": 24, "lo_hz": 3000.0, "hi_hz": 14000.0, "closed_ms": 45.0,
            "open_ms": 330.0, "noise_mix": 0.5},
    "groove": {"tempo_played": 93.5, "tempo_final": 85.0, "swing": 0.58,
               "snare_lay_back_ms": 12.0, "timing_jitter_ms": 4.0, "velocity_jitter": 0.08},
    "room": {"length_s": 0.35, "decay_ms": 80.0, "mix": 0.22},
    "vinyl": {"wow_hz": 0.55, "wow_pct": 0.12, "flutter_hz": 6.0, "flutter_pct": 0.03,
              "crackle_per_s": 8.0, "pops_per_s": 0.5, "hiss_db": -46.0, "wear_lp_hz": 9000.0},
    "sampler": {"rate_hz": 26040, "bits": 12, "out_lp_hz": 13000.0},
    "seed": 21,
}


def env(n, ms):
    return np.exp(-np.arange(n) / SR / (ms / 1000))


def modal_drum(p, vel, rng, length_s=1.0):
    n = int(SR * length_s)
    t = np.arange(n) / SR
    bend = 1 + p.get("pitch_bend", 0.04) * vel * np.exp(-t / 0.03)
    out = np.zeros(n)
    for i, (ratio, g) in enumerate(zip(MEMBRANE, p["mode_gain"])):
        f = p["f0"] * ratio * (1 + rng.normal(0, 0.004))
        dec = p["decay_ms"] / (1 + 0.6 * i)
        phase = 2 * np.pi * np.cumsum(f * bend) / SR + rng.uniform(0, 6.28)
        out += g * np.sin(phase) * env(n, dec)
    # Stick or beater impact: brighter when hit harder
    impact = rng.standard_normal(n) * env(n, p.get("beater_ms", 2.0))
    b, a = signal.butter(2, 800 + 5000 * vel, "lowpass", fs=SR)
    out += 0.6 * signal.lfilter(b, a, impact)
    return out * vel


def snare(p, vel, rng):
    drum = modal_drum(p, vel, rng, 0.8)
    n = len(drum)
    wires = rng.standard_normal(n)
    sos = signal.butter(2, [1800, 9000], "bandpass", fs=SR, output="sos")
    wires = signal.sosfilt(sos, wires) * env(n, p["wires_decay_ms"] * (0.6 + 0.4 * vel))
    follow = np.convolve(np.abs(drum), np.ones(96) / 96, "same")
    wires *= 0.4 + follow / (np.max(follow) + 1e-9)
    out = drum + p["wires_level"] * vel * wires / np.max(np.abs(wires))
    b, a = signal.butter(2, p["dull_lp_hz"] * (0.5 + 0.5 * vel), "lowpass", fs=SR)
    return signal.lfilter(b, a, out)


def hat(p, vel, rng, open_hat=False):
    n = int(SR * (1.2 if open_hat else 0.3))
    t = np.arange(n) / SR
    freqs = np.exp(rng.uniform(np.log(p["lo_hz"]), np.log(p["hi_hz"]), p["partials"]))
    metal = sum(np.sin(2 * np.pi * f * t + rng.uniform(0, 6.28)) for f in freqs) / p["partials"]
    noise = rng.standard_normal(n)
    src = (1 - p["noise_mix"]) * metal + p["noise_mix"] * noise * 0.5
    sos = signal.butter(4, 5000, "highpass", fs=SR, output="sos")
    dec = p["open_ms"] if open_hat else p["closed_ms"] * (0.8 + 0.4 * vel)
    return signal.sosfilt(sos, src) * env(n, dec) * vel


def room_ir(p, rng):
    n = int(SR * p["length_s"])
    ir = rng.standard_normal(n) * env(n, p["decay_ms"])
    b, a = signal.butter(2, 6000, "lowpass", fs=SR)
    ir = signal.lfilter(b, a, ir)
    for ms, g in [(7, 0.5), (11, 0.35), (17, 0.25)]:
        ir[int(SR * ms / 1000)] += g
    return ir / np.sum(np.abs(ir)) * 20


def play_groove(R, rng, bars=4):
    g = R["groove"]
    step = 60 / g["tempo_played"] / 4
    total = int(SR * (bars * 16 * step + 1.5))
    mix = np.zeros(total)
    # An original slow break (not taken from any record). Velocities 0..1.
    bars_pattern = [
        {"kick": {0: 1, 6: .75, 10: .95}, "snare": {4: 1, 12: 1, 7: .22, 15: .2},
         "hat": {i: (.8 if i % 4 == 0 else .5) for i in range(0, 16, 2)}},
        {"kick": {0: 1, 6: .7, 9: .55, 10: .9}, "snare": {4: 1, 12: 1, 9: .18, 14: .25},
         "hat": {**{i: (.8 if i % 4 == 0 else .5) for i in range(0, 16, 2)}, 13: .3}},
        {"kick": {0: 1, 6: .75, 10: .95}, "snare": {4: 1, 12: 1, 7: .22, 15: .2},
         "hat": {i: (.8 if i % 4 == 0 else .5) for i in range(0, 16, 2)}},
        {"kick": {0: 1, 3: .5, 6: .75, 10: .95}, "snare": {4: 1, 11: .3, 12: 1, 15: .35},
         "hat": {i: (.8 if i % 4 == 0 else .5) for i in range(0, 14, 2)}, "open": {14: .7}},
    ]
    for b, bar in enumerate(bars_pattern[:bars]):
        for inst, hits in bar.items():
            for s, vel in hits.items():
                t = (b * 16 + s) * step
                if s % 2 == 1:
                    t += (g["swing"] - 0.5) * 2 * step
                t += rng.normal(0, g["timing_jitter_ms"] / 1000)
                if inst == "snare" and vel > 0.5:
                    t += g["snare_lay_back_ms"] / 1000
                v = float(np.clip(vel * (1 + rng.normal(0, g["velocity_jitter"])), 0.05, 1))
                if inst == "kick":
                    x = modal_drum(R["kick"], v, rng) * 1.0
                elif inst == "snare":
                    x = snare(R["snare"], v, rng) * 0.9
                elif inst == "hat":
                    x = hat(R["hat"], v, rng) * 0.4
                else:
                    x = hat(R["hat"], v, rng, open_hat=True) * 0.35
                pos = max(0, int(SR * t))
                mix[pos:pos + len(x)] += x[: total - pos]
    return mix


def studio_and_vinyl(x, R, rng, crackle_scale=1.0):
    room = signal.fftconvolve(x, room_ir(R["room"], rng))[: len(x)]
    x = x + R["room"]["mix"] * room
    x = np.tanh(1.5 * x / np.max(np.abs(x))) / np.tanh(1.5)  # tape
    sos = signal.butter(2, [45, 11000], "bandpass", fs=SR, output="sos")  # cutting the master
    x = signal.sosfilt(sos, x)
    v = R["vinyl"]
    n = len(x)
    t = np.arange(n) / SR
    speed = 1 + v["wow_pct"] / 100 * np.sin(2 * np.pi * v["wow_hz"] * t) \
        + v["flutter_pct"] / 100 * np.sin(2 * np.pi * v["flutter_hz"] * t)
    read_pos = np.cumsum(speed)
    read_pos = read_pos[read_pos < n - 1]
    x = np.interp(read_pos, np.arange(n), x)
    n = len(x)
    # Worn grooves: loud peaks distort, highs fade
    x = np.tanh(2.2 * x) / np.tanh(2.2)
    b, a = signal.butter(2, v["wear_lp_hz"], "lowpass", fs=SR)
    x = signal.lfilter(b, a, x)
    noise = np.zeros(n)
    for rate, lo, hi in [(v["crackle_per_s"], -36, -20), (v["pops_per_s"], -22, -12)]:
        count = rng.poisson(rate * n / SR)
        for pos in rng.integers(0, n - 200, count):
            noise[pos] += 10 ** (rng.uniform(lo, hi) / 20) * rng.choice([-1, 1])
    sos = signal.butter(2, [700, 6000], "bandpass", fs=SR, output="sos")
    crackle = signal.sosfilt(sos, noise) * 4 * crackle_scale
    sos = signal.butter(2, [1000, 10000], "bandpass", fs=SR, output="sos")
    surface = signal.sosfilt(sos, rng.standard_normal(n)) * 10 ** (v["hiss_db"] / 20)
    return x / np.max(np.abs(x)) + crackle + surface


def sampler(x, R, slow_factor):
    s = R["sampler"]
    # Slow the break down: more samples at the same rate = lower pitch and tempo
    n_out = int(len(x) * slow_factor)
    x = np.interp(np.linspace(0, len(x) - 1, n_out), np.arange(len(x)), x)
    # Reduce to 26 kHz with no anti-alias filter (keeps the grit), then 12 bits
    n_low = int(len(x) * s["rate_hz"] / SR)
    low = x[np.linspace(0, len(x) - 1, n_low).astype(int)]
    low = low / np.max(np.abs(low))
    q = 2 ** (s["bits"] - 1)
    low = np.round(low * q) / q
    # Back to 48 kHz with a zero-order hold, then the sampler's output filter
    up = low[np.minimum((np.arange(len(x)) * s["rate_hz"] / SR).astype(int), n_low - 1)]
    b, a = signal.butter(4, s["out_lp_hz"], "lowpass", fs=SR)
    return signal.lfilter(b, a, up)


def finish(x):
    fade = int(0.01 * SR)
    x[-fade:] *= np.linspace(1, 0, fade)
    return x / np.max(np.abs(x)) * 10 ** (-1 / 20)


def process(x, rng, crackle_scale=1.0):
    slow = RECIPE["groove"]["tempo_played"] / RECIPE["groove"]["tempo_final"]
    return finish(sampler(studio_and_vinyl(x, RECIPE, rng, crackle_scale), RECIPE, slow))


if __name__ == "__main__":
    OUT.mkdir(parents=True, exist_ok=True)
    rng = np.random.default_rng(RECIPE["seed"])
    loop = process(play_groove(RECIPE, rng), rng)
    bars = 4
    loop_len = int(SR * bars * 16 * 60 / RECIPE["groove"]["tempo_final"] / 4)
    write_wav24(OUT / "B1 dusty break - 4-bar loop 85 BPM.wav", loop)
    one_shots = {
        "kick": modal_drum(RECIPE["kick"], 1.0, rng),
        "snare": snare(RECIPE["snare"], 1.0, rng),
        "hat closed": hat(RECIPE["hat"], 0.8, rng),
        "hat open": hat(RECIPE["hat"], 0.8, rng, open_hat=True),
    }
    report = {"loop": {**metrics(loop), "bars_ms": int(loop_len / SR * 1000)}}
    for i, (name, x) in enumerate(one_shots.items(), 1):
        y = process(np.concatenate([x, np.zeros(int(0.3 * SR))]), rng, crackle_scale=0.25)
        write_wav24(OUT / f"B1 dusty break - {i} {name}.wav", y)
        report[name] = metrics(y)
    (OUT / "kit_b1_recipe.json").write_text(json.dumps(RECIPE, indent=2))
    print(json.dumps(report, indent=2))
