"""Chanticleer prototype: kit A1 "Dry box" (tight, dry darkwave).

In the spirit of The Cure's "Seventeen Seconds": every drum miked so closely
that almost no room is left, short decays, and Rototoms that sing at a pitch.
Everything is generated from oscillators and noise; no samples are used,
and the demo groove is original.

Usage: python prototypes/kit_a1_dry_box.py [out_dir]
"""
import json
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).parent))
from darkwave_parts import Kit, close_stage  # noqa: E402


def close(**changes):
    return {"crush": 0.35, "low_db": 2.0, "attack_db": 3.0, "booth_mix": 0.05, "drive": 1.9, "lp_hz": 11000.0,
            "damp_ms": 260.0, **changes}


def rototom(seed, f0, damp):
    """A Rototom is a drum head on a metal frame, with no shell: a clear pitch that
    dips after the blow, with few low overtones."""
    return {"model": "drum_head", "seed": seed, "head_seed": seed, "f0_hz": f0, "glide": 0.16, "glide_ms": 38.0,
            "fade_db_s": 62.0, "ratios": [1.0, 1.59, 2.14, 2.65], "gains_db": [0, -10, -13, -17], "overtone_fade": 2.0,
            "skin_modes": 80, "skin_db": -16.0, "skin_top_hz": 5600.0, "skin_fade_db_s": [110, 260],
            "stick_level": 0.5, "stick_ms": 1.8, "stick_hz": [1400.0, 9500.0], "length_ms": 1000, "level_db": -4.5,
            "stage": close(damp_ms=damp, low_db=1.0)}


HAT = {"model": "bronze_cymbal", "metal_seed": 71, "lo_hz": 450.0, "hi_hz": 15500.0,
       "tilt_hz": [450, 1000, 2600, 5000, 9000, 15500], "spread_db": 4.0}

RECIPE = {
    "sounds": {
        "kick": {"model": "drum_head", "seed": 1101, "head_seed": 1101, "f0_hz": 61.0, "glide": 0.75, "glide_ms": 17.0,
                 "fade_db_s": 88.0, "ratios": [1.0, 1.68, 2.45, 3.3], "gains_db": [0, -4, -10, -15], "overtone_fade": 1.4,
                 "skin_modes": 80, "skin_db": -21.0, "skin_top_hz": 5200.0, "skin_fade_db_s": [130, 280],
                 "stick_level": 0.55, "stick_ms": 2.4, "stick_hz": [1800.0, 6500.0], "length_ms": 700, "level_db": -1.5,
                 "stage": close(crush=0.5, low_db=3.0, drive=2.4, damp_ms=210.0)},
        "snare": {"model": "wired_snare", "seed": 1102, "head_seed": 1102, "f0_hz": 204.0, "glide": 0.12, "glide_ms": 14.0,
                  "fade_db_s": 150.0, "ratios": [1.0, 1.8, 2.32, 2.98], "gains_db": [0, -5, -9, -12], "overtone_fade": 1.1,
                  "skin_modes": 90, "skin_db": -12.0, "skin_top_hz": 6500.0, "skin_fade_db_s": [130, 260],
                  "stick_level": 0.65, "stick_ms": 1.6, "stick_hz": [1500.0, 9500.0], "wire_level": 0.7,
                  "wire_hold_ms": 32.0, "wire_ms": 38.0, "wire_hz": [1800.0, 11000.0], "length_ms": 600, "level_db": -3.0,
                  "stage": close(crush=0.5, drive=2.3, damp_ms=170.0)},
        "tom-1": rototom(1103, 246.0, 240.0),
        "tom-2": rototom(1104, 196.0, 270.0),
        "tom-3": rototom(1105, 147.0, 300.0),
        "tom-floor": rototom(1106, 98.0, 340.0),
        "hat-closed": {**HAT, "seed": 1107, "modes": 300, "tilt_db": [-22, -19, -11, -4, 0, -3],
                       "fade_db_s": [170, 190, 210, 240, 270, 330], "tick_level": 1.5, "splash_level": 0.4,
                       "splash_ms": 7.0, "wash_level": 0.3, "wash_ms": 24.0, "length_ms": 350, "level_db": -13.0,
                       "stage": close(crush=0.1, low_db=0.0, attack_db=1.0, drive=1.2, lp_hz=14500.0, damp_ms=130.0)},
        "hat-open": {**HAT, "seed": 1108, "modes": 440, "tilt_db": [-20, -16, -8, -2, 0, -3],
                     "fade_db_s": [40, 44, 48, 54, 66, 95], "tick_level": 1.2, "splash_level": 0.5, "splash_ms": 18.0,
                     "wash_level": 0.5, "wash_ms": 140.0, "length_ms": 1000, "level_db": -15.0,
                     "stage": close(crush=0.1, low_db=0.0, attack_db=1.0, drive=1.2, lp_hz=14500.0, damp_ms=420.0)},
        "ride": {"model": "bronze_cymbal", "seed": 1109, "metal_seed": 72, "modes": 520, "lo_hz": 320.0, "hi_hz": 14500.0,
                 "tilt_hz": [320, 500, 1000, 2200, 3600, 5500, 8000, 14500], "tilt_db": [-9, -4, -5, -3, 0, -2, -2, -7],
                 "fade_db_s": [26, 24, 22, 24, 28, 40, 60, 100], "spread_db": 6.0, "tick_level": 6.0, "splash_level": 1.2,
                 "splash_ms": 14.0, "wash_level": 0.10, "wash_ms": 180.0, "length_ms": 1800, "level_db": -12.0,
                 "stage": close(crush=0.1, low_db=0.0, attack_db=0.0, drive=1.2, lp_hz=13500.0, damp_ms=900.0)},
        "crash": {"model": "bronze_crash", "seed": 1110, "metal_seed": 73, "modes": 680, "lo_hz": 380.0, "hi_hz": 15500.0,
                  "tilt_hz": [380, 700, 1600, 3500, 6500, 10000, 15500], "tilt_db": [-12, -8, -5, 0, 0, -2, -8],
                  "fade_db_s": [36, 34, 32, 36, 44, 58, 90], "bloom_ms": [2, 3, 8, 16, 20, 24, 26], "spread_db": 5.0,
                  "strike_level": 0.6, "wash_level": 0.35, "wash_ms": 240.0, "length_ms": 2000, "level_db": -9.5,
                  "stage": close(crush=0.1, low_db=0.0, attack_db=0.0, drive=1.3, lp_hz=14000.0, damp_ms=1000.0)},
    },
    "chokes": {"hat-closed": "hats", "hat-open": "hats"},
    "drift": {"tune_pct": 0.25, "decay_pct": 4.0},
    "groove": {"tempo": 152.0, "swing": 0.5, "lay_back_ms": 0.0, "velocity_jitter": 0.05, "seed": 11},
}
KIT = Kit(RECIPE, close_stage)


# An original 12-bar groove (not taken from any song): sound -> [(step, velocity)].
def groove_bars():
    hats = [(s, .9 if s % 4 == 0 else .55) for s in range(0, 16, 2)]
    ride = [(s, .9 if s % 4 == 0 else .55) for s in range(0, 16, 2)]
    a = {"kick": [(0, 1), (6, .8), (8, .9)], "snare": [(4, 1), (12, 1)], "hat-closed": hats}
    b = {"kick": [(0, 1), (8, .9), (10, .8)], "snare": [(4, 1), (12, 1)], "hat-closed": hats[:7], "hat-open": [(14, .8)]}
    c = {**a, "tom-1": [(6, .7), (7, .55)], "tom-3": [(14, .8), (15, .6)]}
    d = {**b, "hat-closed": [], "hat-open": [], "ride": ride, "tom-2": [(10, .7)], "tom-floor": [(14, .85)]}
    fill = {"kick": [(0, 1), (8, .9)], "snare": [(4, 1)], "hat-closed": hats[:3], "tom-1": [(6, .8), (8, .9)],
            "tom-2": [(9, .8), (10, .9)], "tom-3": [(11, .8), (12, .95)], "tom-floor": [(13, .85), (14, 1), (15, .8)]}
    return [a, b, a, c, a, c, b, fill, {**d, "crash": [(0, .9)]}, d, {**d, "tom-1": [(3, .6)]}, fill, {"kick": [(0, 1)], "crash": [(0, 1)]}]


def main():
    out = Path(sys.argv[1] if len(sys.argv) > 1 else "out_a1")
    print(json.dumps(KIT.write(out, "A1 dry box", groove_bars(), "drums without cymbals",
                               ("kick", "snare", "tom-1", "tom-2", "tom-3", "tom-floor")), indent=2))


if __name__ == "__main__":
    main()
