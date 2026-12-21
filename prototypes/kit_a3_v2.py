"""Chanticleer prototype: kit A3 "Cheap analog box", version 2.

Kick and rim are rebuilt as circuit-style models instead of textbook ones:
- a trigger pulse with rounded edges "pings" a resonant filter (like the
  bridged-T resonators in analog drum boxes), instead of a sine oscillator
  or a one-sample impulse;
- the kick's pitch drop comes from the circuit itself: pitch follows
  loudness, so it glides down as the hit dies away;
- an analog output stage adds asymmetric saturation, a coupling-capacitor
  high-pass, a gentle low-pass and a noise floor;
- every hit drifts a little in tuning, decay and pulse width, the way
  analog parts do, so no two hits are identical.
Snare and hats keep their version 1 settings.
"""
import json
import sys
from pathlib import Path

import numpy as np
from scipy import signal

sys.path.insert(0, str(Path(__file__).parent))
from kit_a3_analog_box import RECIPES, SR, hiss, metrics, render, write_wav24  # noqa: E402

OUT = Path(sys.argv[1] if len(sys.argv) > 1 else "out_v2")

RECIPES_V2 = {
    "kick_a_tight": {
        "model": "pinged_resonator_kick", "seed": 11,
        "base_hz": 48.0, "pitch_depth": 1.4, "decay_ms": 110.0, "pulse_ms": 1.0,
        "tick_mix": 0.15, "drive": 1.8, "bias": 0.15, "lp_hz": 9000.0, "length_ms": 700,
    },
    "kick_b_round": {
        "model": "pinged_resonator_kick", "seed": 12,
        "base_hz": 44.0, "pitch_depth": 1.1, "decay_ms": 170.0, "pulse_ms": 1.6,
        "tick_mix": 0.08, "drive": 2.4, "bias": 0.2, "lp_hz": 7000.0, "length_ms": 1300,
    },
    "rim": {
        "model": "pinged_resonator_rim", "seed": 13,
        "res_hz": [480.0, 1700.0], "res_decay_ms": [25.0, 18.0], "res_mix": [1.0, 0.6],
        "pulse_ms": 0.4, "hp_hz": 250.0, "drive": 5.0, "bias": 0.25,
        "gate_ms": 12.0, "stick_noise": 0.15, "lp_hz": 11000.0, "length_ms": 200,
    },
    "drift": {"tune_pct": 1.0, "decay_pct": 4.0, "pulse_pct": 5.0},
}


def trigger_pulse(n, width_ms, smooth_hz):
    p = np.zeros(n)
    p[: max(1, int(width_ms / 1000 * SR))] = 1.0
    b, a = signal.butter(1, smooth_hz, "lowpass", fs=SR)
    return signal.lfilter(b, a, p)


def resonator(exc, base_hz, decay_ms, pitch_depth=0.0, sens=0.0, env_release_ms=15.0):
    """TPT state-variable band-pass; cutoff rises with the output's own level."""
    n = len(exc)
    y = np.zeros(n)
    ic1 = ic2 = env = 0.0
    rel = np.exp(-1 / (env_release_ms / 1000 * SR))
    for i in range(n):
        f = base_hz * (1 + pitch_depth * np.tanh(sens * env))
        g = np.tan(np.pi * f / SR)
        k = 1 / (np.pi * f * decay_ms / 1000)
        a1 = 1 / (1 + g * (g + k))
        a2 = g * a1
        a3 = g * a2
        v3 = exc[i] - ic2
        v1 = a1 * ic1 + a2 * v3
        v2 = ic2 + a2 * ic1 + a3 * v3
        ic1 = 2 * v1 - ic1
        ic2 = 2 * v2 - ic2
        out = k * v1  # unity-gain band-pass
        y[i] = out
        env = max(abs(out), env * rel)
    return y


def analog_out(x, drive, bias, lp_hz, rng, hp_hz=22.0):
    x = x / np.max(np.abs(x))
    sat = np.tanh(drive * (x + bias)) - np.tanh(drive * bias)
    b, a = signal.butter(1, hp_hz, "highpass", fs=SR)
    sat = signal.lfilter(b, a, sat)
    b, a = signal.butter(1, lp_hz, "lowpass", fs=SR)
    sat = signal.lfilter(b, a, sat)
    sat = sat / np.max(np.abs(sat)) + hiss(len(sat), rng)
    fade = int(0.005 * SR)
    sat[-fade:] *= np.linspace(1, 0, fade)
    return sat / np.max(np.abs(sat)) * 10 ** (-1 / 20)


def drifted(p, rng):
    d = RECIPES_V2["drift"]
    q = dict(p)
    q["_tune"] = 1 + rng.normal(0, d["tune_pct"] / 100)
    q["_decay"] = 1 + rng.normal(0, d["decay_pct"] / 100)
    q["_pulse"] = 1 + rng.normal(0, d["pulse_pct"] / 100)
    return q


def kick(p, rng):
    n = int(SR * p["length_ms"] / 1000)
    pulse = trigger_pulse(n, p["pulse_ms"] * p["_pulse"], 3000)
    f0 = p["base_hz"] * p["_tune"]
    dec = p["decay_ms"] * p["_decay"]
    calib = np.max(np.abs(resonator(pulse, f0, dec)))
    body = resonator(pulse, f0, dec, p["pitch_depth"], 2.0 / calib)
    body /= np.max(np.abs(body))
    b, a = signal.butter(1, 100, "highpass", fs=SR)
    tick = signal.lfilter(b, a, pulse)
    tick /= np.max(np.abs(tick))
    return analog_out(body + p["tick_mix"] * tick, p["drive"], p["bias"], p["lp_hz"], rng)


def rim(p, rng):
    n = int(SR * p["length_ms"] / 1000)
    pulse = trigger_pulse(n, p["pulse_ms"] * p["_pulse"], 8000)
    out = np.zeros(n)
    for f, dec, mix in zip(p["res_hz"], p["res_decay_ms"], p["res_mix"]):
        r = resonator(pulse, f * p["_tune"], dec * p["_decay"])
        out += mix * r / np.max(np.abs(r))
    sos = signal.butter(2, p["hp_hz"], "highpass", fs=SR, output="sos")
    out = signal.sosfilt(sos, out)
    out /= np.max(np.abs(out))
    out = np.tanh(p["drive"] * (out + p["bias"])) - np.tanh(p["drive"] * p["bias"])
    t = np.arange(n) / SR
    gate = np.exp(-t / (p["gate_ms"] / 1000)) * np.minimum(1, t / 0.001)
    sos = signal.butter(2, [2500, 7000], "bandpass", fs=SR, output="sos")
    stick = signal.sosfilt(sos, rng.standard_normal(n)) * np.exp(-t / 0.004)
    out = out / np.max(np.abs(out)) * gate + p["stick_noise"] * stick / np.max(np.abs(stick))
    return analog_out(out, 1.2, 0.05, p["lp_hz"], rng)


def render_v2(name, variant=0):
    p = RECIPES_V2[name]
    rng = np.random.default_rng(p["seed"] * 100 + variant)
    q = drifted(p, rng) if variant else {**p, "_tune": 1, "_decay": 1, "_pulse": 1}
    return kick(q, rng) if p["model"].endswith("kick") else rim(q, rng)


def render_v1_variant(name, variant):
    saved = RECIPES[name]["seed"]
    RECIPES[name]["seed"] = saved * 100 + variant
    x = render(name)
    RECIPES[name]["seed"] = saved
    return x


def demo_loop(kick_name, bpm=132, bars=4):
    """The same original 4-bar groove as version 1, now with per-hit variation."""
    n_var = 4
    sounds = {
        "kick": [render_v2(kick_name, v) for v in range(n_var)],
        "rim": [render_v2("rim", v) for v in range(n_var)],
        "snare": [render_v1_variant("snare", v) for v in range(n_var)],
        "hat_closed": [render_v1_variant("hat_closed", v) for v in range(n_var)],
        "hat_open": [render("hat_open")],
    }
    step = 60 / bpm / 4
    total = int(SR * (bars * 16 * step + 1.2))
    mix = np.zeros(total)
    pattern = {
        "kick":       [1, 0, 0, 0, 0, 0, 0, .7, 1, 0, 0, 0, 0, 0, 0, 0],
        "snare":      [0, 0, 0, 0, 1, 0, 0, 0, 0, 0, 0, 0, 1, 0, 0, 0],
        "hat_closed": [.9, 0, .5, 0, .9, 0, .5, 0, .9, 0, .5, 0, .9, 0, .5, 0],
        "rim":        [0, 0, 0, 0, 0, 0, 0, 0, 0, 0, .6, 0, 0, 0, 0, .5],
    }
    levels = {"kick": 1.0, "snare": 0.8, "hat_closed": 0.35, "rim": 0.45, "hat_open": 0.35}
    rng = np.random.default_rng(7)
    counter = {k: 0 for k in sounds}

    def place(name, step_index, vel):
        pos = int(SR * step_index * step)
        s = sounds[name][counter[name] % len(sounds[name])] * vel * levels[name]
        counter[name] += 1
        mix[pos:pos + len(s)] += s[: total - pos] * rng.uniform(0.95, 1.0)

    for bar in range(bars):
        for i in range(16):
            for name, row in pattern.items():
                if row[i] and not (bar == 3 and name == "hat_closed" and i == 14):
                    place(name, bar * 16 + i, row[i])
        if bar == 1:
            place("kick", bar * 16 + 9, 0.6)
    place("hat_open", 3 * 16 + 14, 1.0)
    return mix / np.max(np.abs(mix)) * 10 ** (-1 / 20)


if __name__ == "__main__":
    OUT.mkdir(parents=True, exist_ok=True)
    report = {}
    for name in ["kick_a_tight", "kick_b_round", "rim"]:
        x = render_v2(name)
        label = {"kick_a_tight": "kick A tight", "kick_b_round": "kick B round", "rim": "rim"}[name]
        write_wav24(OUT / f"A3 analog box v2 - {label}.wav", x)
        report[name] = metrics(x)
    write_wav24(OUT / "A3 analog box v2 - demo loop with kick A.wav", demo_loop("kick_a_tight"))
    write_wav24(OUT / "A3 analog box v2 - demo loop with kick B.wav", demo_loop("kick_b_round"))
    (OUT / "kit_a3_v2_recipes.json").write_text(json.dumps(RECIPES_V2, indent=2))
    print(json.dumps(report, indent=2))
