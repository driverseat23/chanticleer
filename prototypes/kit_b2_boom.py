"""Chanticleer prototype: kit B2 "Boom" (deep, dusty trip-hop).

In the spirit of Portishead's "Dummy": crackly sampled drums over a booming low
end. A real-sounding kick with a long sub tail, a fat dull snare, a tight rim and
dusty hats, all through a small room, tape and an old 12-bit sampler.
Everything is generated from oscillators and noise; no samples are used,
and the demo groove is original.

Usage: python prototypes/kit_b2_boom.py [out_dir]
"""
import json
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).parent))
from triphop_parts import Kit, dusty_stage  # noqa: E402


def dusty(**changes):
    return {"room_mix": 0.16, "room_ms": 70.0, "drive": 1.9, "rate_hz": 26040, "bits": 12,
            "lp_hz": 7500.0, "crackle_per_s": 9.0, "crackle_db": -36.0, **changes}


HAT = {"model": "bronze_cymbal", "metal_seed": 91, "lo_hz": 400.0, "hi_hz": 13500.0,
       "tilt_hz": [400, 1000, 2600, 5000, 8500, 13500], "spread_db": 4.5}

RECIPE = {
    "sounds": {
        "kick": {"model": "sub_drum", "seed": 2201, "head_seed": 2201, "f0_hz": 58.0, "glide": 0.6,
                 "glide_ms": 20.0, "fade_db_s": 95.0, "ratios": [1.0, 1.72, 2.55], "gains_db": [0, -8, -15],
                 "overtone_fade": 1.6, "skin_modes": 60, "skin_db": -18.0, "skin_top_hz": 3800.0,
                 "skin_fade_db_s": [120, 260], "stick_level": 0.7, "stick_ms": 3.5,
                 "stick_hz": [900.0, 4200.0], "head_level": 1.15, "sub_hz": 46.0, "sub_glide": 0.7,
                 "sub_glide_ms": 28.0, "sub_hold_ms": 90.0, "sub_ms": 230.0, "sub_drive": 3.8,
                 "sub_lp_hz": 2400.0, "length_ms": 1500, "level_db": -1.5,
                 "stage": dusty(room_mix=0.07, drive=1.7, lp_hz=6000.0)},
        "tom-floor": {"model": "sub_drum", "seed": 2202, "head_seed": 2202, "f0_hz": 74.0, "glide": 0.3,
                      "glide_ms": 30.0, "fade_db_s": 60.0, "ratios": [1.0, 1.52, 2.1], "gains_db": [0, -9, -15],
                      "overtone_fade": 2.0, "skin_modes": 60, "skin_db": -24.0, "skin_top_hz": 3000.0,
                      "skin_fade_db_s": [110, 260], "stick_level": 0.2, "stick_ms": 3.0,
                      "stick_hz": [500.0, 3000.0], "head_level": 0.5, "sub_hz": 41.2, "sub_glide": 0.35,
                      "sub_glide_ms": 45.0, "sub_hold_ms": 380.0, "sub_ms": 520.0, "sub_drive": 5.5,
                      "sub_lp_hz": 2200.0, "length_ms": 3000, "level_db": -4.0,
                      "stage": dusty(room_mix=0.03, drive=1.5, lp_hz=4500.0, crackle_db=-42.0)},
        "snare": {"model": "wired_snare", "seed": 2203, "head_seed": 2203, "f0_hz": 168.0, "glide": 0.14,
                  "glide_ms": 20.0, "fade_db_s": 120.0, "ratios": [1.0, 1.76, 2.28, 2.9],
                  "gains_db": [0, -5, -9, -12], "overtone_fade": 1.1, "skin_modes": 90, "skin_db": -12.0,
                  "skin_top_hz": 5200.0, "skin_fade_db_s": [110, 230], "stick_level": 0.5, "stick_ms": 2.0,
                  "stick_hz": [900.0, 6000.0], "wire_level": 0.75, "wire_hold_ms": 45.0, "wire_ms": 75.0,
                  "wire_hz": [1100.0, 7500.0], "length_ms": 1100, "level_db": -3.0,
                  "stage": dusty(room_mix=0.24, drive=2.4, lp_hz=6500.0)},
        "clap": {"model": "body_clap", "seed": 2204, "burst_gaps_ms": [0.0, 13.0, 24.0, 33.0], "burst_ms": 5.0,
                 "tail_ms": 85.0, "band_hz": [650.0, 5200.0], "body_hz": 170.0, "body_ms": 45.0,
                 "body_level": 0.5, "length_ms": 800, "level_db": -8.0,
                 "stage": dusty(room_mix=0.30, drive=2.4, lp_hz=6500.0)},
        "rim": {"model": "struck_wood", "seed": 2205, "wood_seed": 2205, "modes_hz": [395.0, 820.0, 1490.0, 2360.0],
                "gains_db": [-7, -1, 0, -6], "decay_ms": [26.0, 24.0, 17.0, 10.0], "grain_hz": [2600.0, 8500.0],
                "grain_db": -20.0, "grain_ms": 5.0, "click_level": 0.35, "length_ms": 500, "level_db": -7.0,
                "stage": dusty(room_mix=0.14, room_ms=45.0, drive=2.2, lp_hz=7500.0)},
        "hat-closed": {**HAT, "seed": 2206, "modes": 300, "tilt_db": [-15, -14, -6, -1, 0, -6],
                       "fade_db_s": [120, 140, 150, 170, 210, 280], "tick_level": 1.2, "splash_level": 0.5,
                       "splash_ms": 10.0, "wash_level": 0.5, "wash_ms": 34.0, "length_ms": 450, "level_db": -13.0,
                       "stage": dusty(room_mix=0.10, drive=1.6, lp_hz=8500.0)},
        "hat-open": {**HAT, "seed": 2207, "modes": 440, "tilt_db": [-14, -11, -5, 0, 0, -6],
                     "fade_db_s": [30, 34, 38, 44, 58, 90], "tick_level": 1.0, "splash_level": 0.5,
                     "splash_ms": 20.0, "wash_level": 0.5, "wash_ms": 170.0, "length_ms": 1500, "level_db": -15.0,
                     "stage": dusty(room_mix=0.10, drive=1.6, lp_hz=8500.0)},
        "ride": {"model": "bronze_cymbal", "seed": 2208, "metal_seed": 92, "modes": 520, "lo_hz": 280.0,
                 "hi_hz": 12500.0, "tilt_hz": [280, 500, 1000, 2200, 3600, 5500, 8000, 12500],
                 "tilt_db": [-5, -1, -3, -2, 0, -3, -4, -10], "fade_db_s": [18, 16, 15, 16, 20, 34, 55, 95],
                 "spread_db": 6.0, "tick_level": 5.0, "splash_level": 1.2, "splash_ms": 16.0, "wash_level": 0.12,
                 "wash_ms": 220.0, "length_ms": 2600, "level_db": -12.5,
                 "stage": dusty(room_mix=0.12, drive=1.5, lp_hz=8000.0)},
        "shaker": {"model": "bead_shaker", "seed": 2209, "band_hz": [2800.0, 8000.0], "swell_ms": 34.0,
                   "decay_ms": 26.0, "grains_per_s": 3200.0, "length_ms": 300, "level_db": -15.0,
                   "stage": dusty(room_mix=0.12, drive=1.5, lp_hz=8000.0)},
        "tom-1": {"model": "drum_head", "seed": 2210, "head_seed": 2210, "f0_hz": 112.0, "glide": 0.25,
                  "glide_ms": 45.0, "fade_db_s": 62.0, "ratios": [1.0, 1.55, 2.1, 2.7], "gains_db": [0, -9, -13, -17],
                  "overtone_fade": 2.2, "skin_modes": 80, "skin_db": -15.0, "skin_top_hz": 4200.0,
                  "skin_fade_db_s": [90, 240], "stick_level": 0.4, "stick_ms": 2.4, "stick_hz": [900.0, 6000.0],
                  "length_ms": 1300, "level_db": -5.0, "stage": dusty(room_mix=0.22, drive=2.2, lp_hz=6000.0)},
    },
    "chokes": {"hat-closed": "hats", "hat-open": "hats", "tom-floor": "bass"},
    "drift": {"tune_pct": 0.3, "decay_pct": 5.0},
    "groove": {"tempo": 86.0, "swing": 0.60, "lay_back_ms": 14.0, "velocity_jitter": 0.07, "seed": 22},
}
KIT = Kit(RECIPE, dusty_stage)


# An original 8-bar groove (not taken from any song): sound -> [(step, velocity)].
def groove_bars():
    hats = [(s, .85 if s % 4 == 0 else .5) for s in range(0, 16, 2)]
    ride = [(s, .9 if s % 4 == 0 else .55) for s in range(0, 16, 2)]
    a = {"kick": [(0, 1), (7, .6), (10, .9)], "snare": [(4, 1), (12, 1), (15, .22)], "hat-closed": hats,
         "rim": [(6, .5)]}
    b = {"kick": [(0, 1), (3, .55), (10, .95)], "snare": [(4, 1), (9, .2), (12, 1)],
         "hat-closed": hats[:7], "hat-open": [(14, .8)], "rim": [(7, .45), (15, .6)]}
    c = {**a, "ride": ride, "hat-closed": [], "clap": [(12, .8)], "shaker": [(s, .4 + .3 * (s % 4 == 2)) for s in range(16)],
         "tom-floor": [(0, .9), (10, .7)]}
    fill = {"kick": [(0, 1), (10, .9)], "snare": [(4, 1), (13, .5), (15, .8)], "ride": ride[:5],
            "tom-1": [(10, .7), (11, .5), (14, .9)], "tom-floor": [(0, .9)], "clap": [(4, .6)]}
    return [a, b, a, {**b, "tom-1": [(13, .6), (14, .8)]}, c, {**c, "kick": b["kick"]}, c, fill, {"kick": [(0, 1)], "tom-floor": [(0, .9)], "ride": [(0, .8)]}]


def main():
    out = Path(sys.argv[1] if len(sys.argv) > 1 else "out_b2")
    print(json.dumps(KIT.write(out, "B2 boom", groove_bars(), "kick, snare and sub only",
                               ("kick", "snare", "tom-floor")), indent=2))


if __name__ == "__main__":
    main()
