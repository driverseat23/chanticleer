"""Chanticleer prototype: kit B4 "Dub space" (sparse trip-hop with long echoes).

Few drums and a lot of air: rimshots, hand drums, wood and shakers sent into a
spring reverb and a tape echo that darkens with every repeat.
The echo is part of each sound, 536 ms apart: three sixteenths at 84 BPM.
Everything is generated from oscillators and noise; no samples are used,
and the demo groove is original.

Usage: python prototypes/kit_b4_dub_space.py [out_dir]
"""
import json
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).parent))
from triphop_parts import Kit, dub_stage  # noqa: E402

ECHO_MS = 60000 / 84 * 0.75


def dub(**changes):
    return {"drive": 1.6, "echo_mix": 0.0, "echo_ms": round(ECHO_MS, 1), "feedback": 0.55, "echo_lp_hz": 2600.0,
            "spring_mix": 0.12, "spring_s": 1.6, "lp_hz": 8500.0, **changes}


def hand_drum(seed, f0, fade, length, stage):
    """Conga-like: a thick skin on a tall wooden shell, struck with the fingers."""
    return {"model": "drum_head", "seed": seed, "head_seed": seed, "f0_hz": f0, "glide": 0.07, "glide_ms": 22.0,
            "fade_db_s": fade, "ratios": [1.0, 1.98, 2.86, 3.7], "gains_db": [0, -11, -14, -19], "overtone_fade": 2.0,
            "skin_modes": 60, "skin_db": -19.0, "skin_top_hz": 4200.0, "skin_fade_db_s": [170, 330],
            "stick_level": 0.32, "stick_ms": 3.5, "stick_hz": [600.0, 3500.0], "length_ms": length,
            "level_db": -7.0, "stage": stage}


HAT = {"model": "bronze_cymbal", "metal_seed": 97, "lo_hz": 400.0, "hi_hz": 14500.0,
       "tilt_hz": [400, 1000, 2600, 5000, 9000, 14500], "spread_db": 4.5}

RECIPE = {
    "sounds": {
        # Version 2: Matteo found the first kick weak and the first rim not good. The kick now
        # drops from a firm 125 Hz to 50 Hz and is saturated, so its body is heard, not only felt.
        "kick": {"model": "sub_drum", "seed": 2411, "head_seed": 2411, "f0_hz": 82.0, "glide": 0.55, "glide_ms": 26.0,
                 "fade_db_s": 62.0, "ratios": [1.0, 1.6, 2.35, 3.2], "gains_db": [0, -4, -9, -14], "overtone_fade": 1.4,
                 "skin_modes": 80, "skin_db": -18.0, "skin_top_hz": 3600.0, "skin_fade_db_s": [120, 260],
                 "stick_level": 0.6, "stick_ms": 3.5, "stick_hz": [900.0, 4200.0], "head_level": 1.25, "sub_hz": 51.0,
                 "sub_glide": 1.45, "sub_glide_ms": 58.0, "sub_hold_ms": 80.0, "sub_ms": 120.0, "sub_drive": 6.0,
                 "sub_lp_hz": 2600.0, "length_ms": 1200, "level_db": -1.5,
                 "stage": dub(spring_mix=0.03, drive=6.0, lp_hz=6500.0)},
        "rim": {"model": "cross_stick", "seed": 2412, "wood_seed": 2412, "contact_ms": 0.28, "bounce_ms": 2.6,
                "bounce_level": 0.3, "stick_hz": [545.0, 1180.0, 1765.0, 2890.0], "stick_db": [-5, 0, -2, -7],
                "stick_modes": 45, "crowd_db": -17.0, "stick_ms": 26.0, "damping_hz": 1500.0,
                "shell_hz": [205.0, 338.0, 472.0], "shell_db": [0, -4, -8], "shell_ms": [38.0, 24.0, 17.0],
                "body_level": 0.5, "click_level": 0.22, "wire_level": 0.05, "wire_ms": 55.0, "length_ms": 3800,
                "level_db": -5.0, "stage": dub(drive=2.2, echo_mix=0.36, spring_mix=0.16)},
        "snare": {"model": "wired_snare", "seed": 2403, "head_seed": 2403, "f0_hz": 232.0, "glide": 0.10, "glide_ms": 14.0,
                  "fade_db_s": 120.0, "ratios": [1.0, 1.82, 2.35, 3.05], "gains_db": [0, -5, -8, -11], "overtone_fade": 1.0,
                  "skin_modes": 90, "skin_db": -14.0, "skin_top_hz": 6500.0, "skin_fade_db_s": [120, 240],
                  "stick_level": 0.55, "stick_ms": 1.6, "stick_hz": [1400.0, 9000.0], "wire_level": 0.45,
                  "wire_hold_ms": 25.0, "wire_ms": 45.0, "wire_hz": [1800.0, 9500.0], "length_ms": 2200, "level_db": -4.5,
                  "stage": dub(spring_mix=0.38, spring_s=2.0)},
        "hat-closed": {**HAT, "seed": 2404, "modes": 300, "tilt_db": [-16, -16, -9, -3, 0, -4],
                       "fade_db_s": [130, 150, 170, 190, 220, 280], "tick_level": 1.2, "splash_level": 0.4,
                       "splash_ms": 8.0, "wash_level": 0.35, "wash_ms": 28.0, "length_ms": 500, "level_db": -14.0,
                       "stage": dub(spring_mix=0.05, drive=1.2, lp_hz=11000.0)},
        "hat-open": {**HAT, "seed": 2405, "modes": 440, "tilt_db": [-20, -16, -7, -2, 0, -4],
                     "fade_db_s": [28, 32, 36, 42, 54, 85], "tick_level": 1.0, "splash_level": 0.5, "splash_ms": 18.0,
                     "wash_level": 0.5, "wash_ms": 190.0, "length_ms": 1700, "level_db": -15.0,
                     "stage": dub(spring_mix=0.09, drive=1.2, lp_hz=10500.0)},
        "shaker": {"model": "bead_shaker", "seed": 2406, "band_hz": [3600.0, 10000.0], "swell_ms": 30.0,
                   "decay_ms": 24.0, "grains_per_s": 2800.0, "length_ms": 500, "level_db": -15.0,
                   "stage": dub(spring_mix=0.05, drive=1.2, lp_hz=11000.0)},
        "tambourine": {"model": "jingles", "seed": 2407, "metal_seed": 98, "pairs": 7, "lo_hz": 3600.0, "hi_hz": 12500.0,
                       "rattle_ms": 45.0, "gap_ms": 10.0, "ring_ms": 36.0, "hand_level": 0.3, "length_ms": 1600,
                       "level_db": -14.0, "stage": dub(spring_mix=0.16, drive=1.2, lp_hz=10000.0)},
        "tom-1": hand_drum(2408, 218.0, 95.0, 1800, dub(spring_mix=0.14)),
        "tom-2": hand_drum(2409, 163.0, 72.0, 1800, dub(spring_mix=0.14)),
        "perc": {"model": "struck_wood", "seed": 2410, "wood_seed": 2410, "modes_hz": [742.0, 1210.0, 2040.0, 3150.0],
                 "gains_db": [0, -9, -10, -15], "decay_ms": [42.0, 24.0, 14.0, 8.0], "grain_hz": [2500.0, 7000.0],
                 "grain_db": -26.0, "grain_ms": 4.0, "click_level": 0.2, "length_ms": 4200, "level_db": -8.0,
                 "stage": dub(echo_mix=0.55, feedback=0.6, spring_mix=0.30, spring_s=2.2)},
    },
    "chokes": {"hat-closed": "hats", "hat-open": "hats"},
    "drift": {"tune_pct": 0.3, "decay_pct": 5.0},
    "groove": {"tempo": 84.0, "swing": 0.55, "lay_back_ms": 8.0, "velocity_jitter": 0.07, "seed": 24},
}
KIT = Kit(RECIPE, dub_stage)


# An original 8-bar groove (not taken from any song): sound -> [(step, velocity)].
def groove_bars():
    shake = [(s, .8 if s % 4 == 2 else .4) for s in range(16)]
    hats = [(s, .8) for s in (2, 6, 10, 14)]
    hands = {"tom-1": [(3, .6), (11, .55)], "tom-2": [(6, .8), (14, .7), (15, .5)]}
    a = {"kick": [(0, 1), (10, .8)], "rim": [(4, .9)], "shaker": shake}
    b = {"kick": [(0, 1), (7, .6)], "rim": [(4, .9)], "shaker": shake, "perc": [(13, .8)]}
    c = {"kick": [(0, 1), (10, .8)], "rim": [(4, .9)], "snare": [(12, .9)], "hat-closed": hats, "shaker": shake, **hands}
    d = {"kick": [(0, 1), (7, .6), (10, .8)], "snare": [(4, .8), (12, .9)], "hat-closed": hats[:3],
         "hat-open": [(14, .8)], "tambourine": [(4, .7), (12, .8)], "shaker": shake, **hands, "perc": [(9, .6)]}
    end = {"kick": [(0, 1)], "rim": [(4, 1)], "perc": [(10, .8)]}
    return [a, b, c, {**c, "perc": [(9, .6)]}, d, d, c, end]


def main():
    out = Path(sys.argv[1] if len(sys.argv) > 1 else "out_b4")
    print(json.dumps(KIT.write(out, "B4 dub space", groove_bars(), "kick, rim and wood only",
                               ("kick", "rim", "perc")), indent=2))


if __name__ == "__main__":
    main()
