"""Shared parts for the trip-hop kits B2, B3 and B4: struck wood, jingles, a drum
with a sub tail, and the stages that give each kit its space (dusty sampler, blown
practice amp, spring reverb and tape echo).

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
import kit_c2_soft_bounce as c2  # noqa: E402
from kit_a3_analog_box import SR, metrics, write_wav24  # noqa: E402
from kit_c3_crooked_swing import cymbal, equaliser  # noqa: E402


def highpass(x, hz, order=2):
    return signal.sosfilt(signal.butter(order, hz, "highpass", fs=SR, output="sos"), x)


# ---------------------------------------------------------------- instruments

def sub_drum(p, n, tune, dec, rng):
    """A real drum head for the punch, with a long, slightly saturated low tone
    under it. The tone swells in just behind the blow, so the two feel like one."""
    t = np.arange(n) / SR
    head = c1.unit(a3n.drum(p, n, tune, dec, rng))
    f = p["sub_hz"] * tune * (1 + p["sub_glide"] * np.exp(-t * 1000 / p["sub_glide_ms"]))
    hold = p["sub_hold_ms"] / 1000
    amp = np.clip(t / 0.006, 0, 1) * np.where(t < hold, 1.0, np.exp(-(t - hold) / (p["sub_ms"] * dec / 1000)))
    tone = c1.clip(np.sin(2 * np.pi * np.cumsum(f) / SR) * amp, p["sub_drive"], 0.15)
    return p["head_level"] * head + c1.lowpass(tone, p["sub_lp_hz"])


def circuit_808(p, n, tune, dec, rng):
    """The bass drum of the Roland TR-808, after K. J. Werner's study of its circuit
    (DAFx 2014). A 1 ms pulse knocks a resonant filter, which then rings by itself as
    an almost pure low tone. For the first 6 ms the circuit is tuned more than an
    octave higher, which makes the thump; a second small knock follows as it lets go;
    then the pitch "sighs" down by a couple of semitones while the tone dies away."""
    t = np.arange(n) / SR
    push = np.zeros(n)
    push[: int(SR * p["pulse_ms"] / 1000)] = 1.0
    push = c1.lowpass(push, 3000, 1)
    high = int(SR * p["attack_ms"] / 1000)
    push[high:] -= p["second_knock"] * push[: n - high]
    settle = 1 / (1 + np.exp(np.minimum((t * 1000 - p["attack_ms"]) / 0.5, 60)))  # 1 during the attack, then 0
    f = p["f0_hz"] * tune * (1 + p["sigh"] * np.exp(-t * 1000 / p["sigh_ms"]) + (p["attack_ratio"] - 1) * settle)
    g = np.tan(np.pi * f / SR)
    k = 1 / (np.pi * f * p["ring_ms"] * dec / 1000)
    out, a, b = np.empty(n), 0.0, 0.0
    for i in range(n):  # a band-pass filter whose tuning moves while it rings
        v = (a + g[i] * (push[i] - b)) / (1 + g[i] * (g[i] + k[i]))
        low = b + g[i] * v
        a, b = 2 * v - a, 2 * low - b
        out[i] = v
    # The amplifier rounds off the loud start, so the first moments carry overtones
    body = c1.clip(c1.unit(out), p["drive"], p["bias"])
    click = c1.unit(c1.lowpass(highpass(push, 150, 1), p["tone_hz"], 1))
    return c1.unit(body) + p["click_level"] * click


def struck_wood(p, n, tune, dec, rng):
    """Wood on wood or on a metal rim: a few clear tones, two dozen tiny ones that
    vanish within milliseconds, and the click of the contact itself."""
    wood = np.random.default_rng(p["wood_seed"])  # the same piece of wood on every hit
    t = np.arange(n) / SR
    out = np.zeros(n)
    for f, db, ms in zip(p["modes_hz"], p["gains_db"], p["decay_ms"]):
        level = 10 ** ((db + rng.normal(0, 1.0)) / 20)
        out += level * np.sin(2 * np.pi * f * tune * t + rng.uniform(0, 0.8)) * np.exp(-t * 1000 / (ms * dec))
    freqs = wood.uniform(p["grain_hz"][0], p["grain_hz"][1], 24)
    times = wood.uniform(0.5, 1.5, 24) * p["grain_ms"]
    for f, ms in zip(freqs, times):
        out += 10 ** ((p["grain_db"] + rng.normal(0, 2.5)) / 20) \
            * np.sin(2 * np.pi * f * tune * t + rng.uniform(0, 6.28)) * np.exp(-t * 1000 / ms)
    click = c1.unit(c1.bandpass(rng.standard_normal(n) * c1.env(n, 0.8), 1200, 9000))
    return c1.unit(out) * np.minimum(1, t / 0.0003) + p["click_level"] * click


def cross_stick(p, n, tune, dec, rng):
    """A rim click: the stick lies across the snare drum and its shoulder is knocked
    on the metal rim. The blow is one short push plus a tiny bounce. It shakes three
    things at once: the stick (held by a hand, so its tones die fast, the high ones
    first), the drum's head and shell underneath, which give the "tok" its body, and,
    faintly, the snare wires."""
    wood = np.random.default_rng(p["wood_seed"])  # the same stick and drum on every hit
    t = np.arange(n) / SR

    # The push on the rim: half a sine wave, then a softer bounce
    push = np.zeros(n)
    width = int(SR * p["contact_ms"] / 1000)
    push[:width] = np.sin(np.pi * np.arange(width) / width)
    late = int(SR * p["bounce_ms"] * rng.uniform(0.85, 1.15) / 1000)
    push[late:late + width] += p["bounce_level"] * np.sin(np.pi * np.arange(width) / width)

    # Stick: many crowded tones around a few strong ones, damped like wood
    freqs = np.concatenate([p["stick_hz"], wood.uniform(700, 7500, p["stick_modes"])])
    levels = np.concatenate([p["stick_db"], wood.normal(p["crowd_db"], 4, p["stick_modes"])])
    ring = np.zeros(n)
    short = min(n, int(0.25 * SR))
    for f, db in zip(freqs, levels + rng.normal(0, 1.2, len(freqs))):
        life = p["stick_ms"] * dec / (1 + (f / p["damping_hz"]) ** 1.3) / 1000
        ring[:short] += 10 ** (db / 20) * np.sin(2 * np.pi * f * tune * t[:short]) * np.exp(-t[:short] / life)

    # Head and shell, pressed by the stick and the hand, so short and a little low
    bend = 2 * np.pi * np.cumsum(1 + 0.10 * np.exp(-t / 0.012)) / SR
    body = np.zeros(n)
    for f, db, ms in zip(p["shell_hz"], p["shell_db"], p["shell_ms"]):
        body += 10 ** (db / 20) * np.sin(f * tune * bend) * np.exp(-t * 1000 / (ms * dec))

    knock = c1.unit(signal.fftconvolve(push, c1.unit(ring))[:n])
    thud = c1.unit(signal.fftconvolve(push, body)[:n])
    click = c1.unit(c1.bandpass(rng.standard_normal(n) * c1.env(n, 0.5), 2500, 9000))
    wires = c1.unit(c1.bandpass(rng.standard_normal(n) * c1.env(n, p["wire_ms"]), 2000, 8000))
    wires *= np.clip((t - 0.003) / 0.004, 0, 1)
    return knock + p["body_level"] * thud + p["click_level"] * click + p["wire_level"] * wires


def jingles(p, n, tune, dec, rng):
    """A tambourine: pairs of thin steel discs that rattle against each other,
    many quick knocks at first and then fewer and softer."""
    steel = np.random.default_rng(p["metal_seed"])
    pairs = p["pairs"]
    tones = steel.uniform(p["lo_hz"], p["hi_hz"], (pairs, 4))
    out = np.zeros(n)
    for k in range(pairs):
        when = rng.uniform(0, 0.004)
        while when < p["rattle_ms"] * dec * 4 / 1000:
            i = int(when * SR)
            t = np.arange(min(n - i, int(0.35 * SR))) / SR
            if len(t) == 0:
                break
            hit = np.exp(-when * 1000 / (p["rattle_ms"] * dec)) * rng.uniform(0.35, 1.0)
            knock = sum(np.sin(2 * np.pi * f * tune * t + ph) * np.exp(-t * 1000 / (p["ring_ms"] * dec * (6000 / f) ** 0.5))
                        for f, ph in zip(tones[k], rng.uniform(0, 6.28, 4)))
            out[i:i + len(t)] += hit * knock * np.minimum(1, t / 0.0002)
            when += rng.uniform(0.4, 1.6) * p["gap_ms"] / 1000
    hand = c1.unit(c1.bandpass(rng.standard_normal(n) * c1.env(n, 5.0), 250, 1400))
    return c1.unit(out) + p["hand_level"] * hand


# ---------------------------------------------------------------- stages

def dusty_stage(x, s, rng):
    """Played in a small room, saturated on tape, pressed to a record and sampled
    at 12 bits: thick lows, dull top, a little grit and crackle."""
    n = len(x)
    size = int(SR * s["room_ms"] * 5 / 1000)
    room = c1.bandpass(rng.standard_normal(size) * c1.env(size, s["room_ms"]), 180, 5000)
    room[: int(0.005 * SR)] = 0
    x = c1.unit(x)
    x = x + s["room_mix"] * signal.fftconvolve(x, room / np.sqrt(np.sum(room ** 2)))[:n]
    x = c1.unit(c1.clip(c1.unit(x), s["drive"], 0.08))
    held = x[(np.floor(np.arange(n) * s["rate_hz"] / SR) * SR / s["rate_hz"]).astype(int)]
    q = 2 ** (s["bits"] - 1)
    x = c1.lowpass(np.round(held * q) / q, s["lp_hz"], 4)
    dust = np.where(rng.random(n) < s["crackle_per_s"] / SR, rng.normal(0, 1, n), 0.0)
    return sink(highpass(x, 28) + 10 ** (s["crackle_db"] / 20) * 4 * c1.bandpass(dust, 900, 6000))


def sink(x, share=0.25):
    """Let the last quarter fade smoothly to nothing instead of being cut off."""
    end = int(share * len(x))
    return np.concatenate([x[:-end], x[-end:] * np.linspace(1, 0, end) ** 1.5])


def follow_level(x, attack_ms, release_ms):
    """How loud the signal is, reacting fast to hits and letting go slowly."""
    block = 16
    peaks = np.max(np.abs(np.pad(x, (0, -len(x) % block)).reshape(-1, block)), axis=1)
    up, down = np.exp(-block / SR * 1000 / attack_ms), np.exp(-block / SR * 1000 / release_ms)
    out, level = np.empty(len(peaks)), 0.0
    for i, v in enumerate(peaks):
        k = up if v > level else down
        level = k * level + (1 - k) * v
        out[i] = level
    return np.interp(np.arange(len(x)), np.arange(len(peaks)) * block, out)


def amp_stage(x, s, rng):
    """Drums played back through a small practice amp turned up too far, recorded
    in the room, with a compressor that grabs each hit and then lets the room
    rush back up. A little of the clean low end stays, or the kick would vanish."""
    n = len(x)
    x = c1.unit(x)
    lows = c1.lowpass(x, 120)
    y = highpass(x, 70, 1)
    y = c1.clip(y, s["drive"], 0.22)              # first valve: lopsided
    y = c1.lowpass(highpass(y, 60, 1), 7500)
    y = c1.clip(c1.unit(y), 0.55 * s["drive"])    # power stage: flattens both sides
    # An 8-inch speaker in a small box: a bump in the lows, a bark in the mids, no top
    y = equaliser(y, [[125, 1.1, 5.0], [480, 0.9, -3.0], [2300, 1.2, 5.5]])
    y = c1.lowpass(highpass(y, 75), s["speaker_hz"], 4)
    y = c1.unit(y)
    size = int(SR * s["room_ms"] * 5 / 1000)
    fixed = np.random.default_rng(9003)  # the same room for every drum
    room = c1.bandpass(fixed.standard_normal(size) * c1.env(size, s["room_ms"]), 220, 4200)
    room[: int(0.004 * SR)] = 0
    y = y + s["room_mix"] * signal.fftconvolve(y, room / np.sqrt(np.sum(room ** 2)))[:n]
    y = c1.unit(y) + s["clean_low"] * lows / max(1e-9, np.max(np.abs(lows)))
    level = follow_level(c1.unit(y), s["attack_ms"], s["release_ms"])
    y = c1.unit(y) * (0.12 / np.maximum(level, 0.12)) ** s["squash"]
    return sink(highpass(c1.clip(c1.unit(y), 3.2), 32))


@lru_cache(maxsize=None)
def spring_response(seconds):
    """Two steel springs. A wave runs along each and bounces back again and again;
    high tones travel slower than low ones, which bends every echo into a "boing"."""
    size = 2 ** int(np.ceil(np.log2(SR * (seconds + 1.0))))
    f = np.fft.rfftfreq(size, 1 / SR)
    total = np.zeros(len(f), complex)
    for trip, top, side in [(0.033, 4300.0, 1.0), (0.0412, 3700.0, -0.8)]:
        inside = f < 0.985 * top
        delay = trip * top * np.arcsin(np.minimum(f / top, 0.985))  # integral of the delay over frequency
        keep = 10 ** (-3 * 2 * trip / seconds) * np.exp(-(f / top) ** 2 * 0.12)
        for k in range(int(seconds / (2 * trip)) + 1):
            total += side * inside * (-1) ** k * keep ** k * np.exp(-2j * np.pi * (2 * k + 1) * delay)
    ir = np.fft.irfft(total, size)[: int(SR * seconds)]
    ir = c1.bandpass(ir, 180, 4000)
    ir *= np.linspace(1, 0, len(ir)) ** 0.5
    return ir / np.sqrt(np.sum(ir ** 2))


def dub_stage(x, s, rng):
    """A mixing desk in a dub studio: the dry hit, a tape echo that gets darker
    with every repeat, and a spring reverb fed by both."""
    n = len(x)
    x = c1.unit(c1.clip(c1.unit(x), s["drive"], 0.1))
    echo = np.zeros(n)
    if s["echo_mix"]:
        step, turn = int(SR * s["echo_ms"] / 1000), x
        for _ in range(12):
            if step >= n:
                break
            turn = np.concatenate([np.zeros(step), turn[:-step]])
            turn = c1.lowpass(highpass(turn, 170, 1), s["echo_lp_hz"])
            turn = s["feedback"] * np.tanh(1.6 * turn) / 1.6
            echo += turn
        echo /= s["feedback"]
    wet = signal.fftconvolve(x + s["echo_mix"] * echo, spring_response(s["spring_s"]))[:n]
    y = x + s["echo_mix"] * echo + s["spring_mix"] * wet
    return sink(c1.lowpass(highpass(c1.clip(c1.unit(y), 1.2), 18), s["lp_hz"]))


# ---------------------------------------------------------------- kits

MODELS = {"circuit_808": circuit_808, "sub_drum": sub_drum, "struck_wood": struck_wood, "jingles": jingles, "cross_stick": cross_stick,
          "drum_head": a3n.drum, "wired_snare": a3n.snare, "bronze_cymbal": cymbal,
          "bronze_crash": a3n.crash, "body_clap": c2.clap, "bead_shaker": c2.shaker}


class Kit:
    """A kit made of the parts above. Sounds are named after their pads."""

    def __init__(self, recipe, stage):
        self.recipe, self.stage = recipe, stage
        self.names = tuple(recipe["sounds"])
        self.render = lru_cache(maxsize=None)(self._render)

    def _render(self, name, round_robin=0, semitones=0.0):
        p = self.recipe["sounds"][name]
        return c1.render_hit(MODELS[p["model"]], p, p["seed"], self.recipe["drift"],
                             [(self.stage, p["stage"])], round_robin, semitones)

    def play(self, bars, only=None, tail_s=2.5):
        """Mix a groove the way the app plays it: round robins, levels, choke groups."""
        g = self.recipe["groove"]
        rng = np.random.default_rng(g["seed"])
        step = 60 / g["tempo"] / 4
        total = int(SR * (len(bars) * 16 * step + tail_s))
        tracks, turn = {}, {}
        for pos, name, vel in sorted((b * 16 + s, name, v) for b, bar in enumerate(bars)
                                     for name, hits in bar.items() for s, v in hits):
            late = g["lay_back_ms"] / 1000 if name in ("snare", "clap") else 0
            t = pos * step + ((g["swing"] - 0.5) * 2 * step if pos % 2 == 1 else 0) + late
            gain = vel * (1 + rng.normal(0, g["velocity_jitter"])) * 10 ** (self.recipe["sounds"][name]["level_db"] / 20)
            i, k = int(SR * t), turn.get(name, 0)
            turn[name] = k + 1
            group = self.recipe["chokes"].get(name, name)
            track = tracks.setdefault(group, np.zeros(total))
            if name in self.recipe["chokes"]:
                f = min(int(0.005 * SR), total - i)
                track[i:i + f] *= np.linspace(1, 0, f)
                track[i + f:] = 0
            if only is None or name in only:
                x = self.render(name, k % 4)[: total - i] * gain
                track[i:i + len(x)] += x
        return np.tanh(1.1 * sum(tracks.values()))

    def write(self, out, title, bars, drums_label, drums):
        out.mkdir(parents=True, exist_ok=True)
        peak = 10 ** (-1 / 20)
        bpm = round(self.recipe["groove"]["tempo"])
        write_wav24(out / f"{title} - 1 full groove {bpm} BPM.wav", c1.unit(self.play(bars)) * peak)
        write_wav24(out / f"{title} - 2 {drums_label}.wav", c1.unit(self.play(bars, drums)) * peak)
        write_wav24(out / f"{title} - 3 each sound twice.wav", c1.line_up(self.names, self.render))
        return {name: metrics(self.render(name)) for name in self.names}
