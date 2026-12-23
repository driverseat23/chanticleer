"""Chanticleer prototype: kit A4 "Indie live kit" (bright, driving 80s indie).

In the spirit of The Smiths' "The Queen Is Dead": a punchy live kit led by the
floor tom, plate reverb on the toms only, an electronic snare layered under the
real one, and tambourine and shaker on top.
Everything is generated from oscillators and noise; no samples are used,
and the demo groove is original.

Usage: python prototypes/kit_a4_indie_live.py [out_dir]
"""
import json
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).parent))
from darkwave_parts import Kit, bright_room_stage  # noqa: E402


def live(**changes):
    return {"crush": 0.35, "booth_mix": 0.16, "plate_mix": 0.0, "plate_s": 1.5, "low_db": 2.0, "attack_db": 3.0,
            "drive": 1.8, "lp_hz": 13000.0, **changes}


def tom(seed, f0, fade, length):
    return {"model": "drum_head", "seed": seed, "head_seed": seed, "f0_hz": f0, "glide": 0.22, "glide_ms": 48.0,
            "fade_db_s": fade, "ratios": [1.0, 1.52, 2.06, 2.63], "gains_db": [0, -8, -12, -16], "overtone_fade": 2.3,
            "skin_modes": 90, "skin_db": -14.0, "skin_top_hz": 5600.0, "skin_fade_db_s": [90, 250],
            "stick_level": 0.5, "stick_ms": 2.0, "stick_hz": [1200.0, 9500.0], "length_ms": length, "level_db": -4.0,
            "stage": live(plate_mix=0.24, low_db=2.5)}


HAT = {"model": "bronze_cymbal", "metal_seed": 77, "lo_hz": 420.0, "hi_hz": 16000.0,
       "tilt_hz": [420, 1000, 2600, 5000, 9000, 16000], "spread_db": 4.5}

RECIPE = {
    "sounds": {
        "kick": {"model": "drum_head", "seed": 1401, "head_seed": 1401, "f0_hz": 63.0, "glide": 0.6, "glide_ms": 19.0,
                 "fade_db_s": 80.0, "ratios": [1.0, 1.7, 2.5, 3.4], "gains_db": [0, -4, -10, -15], "overtone_fade": 1.4,
                 "skin_modes": 80, "skin_db": -20.0, "skin_top_hz": 5600.0, "skin_fade_db_s": [120, 270],
                 "stick_level": 0.6, "stick_ms": 2.4, "stick_hz": [1800.0, 7000.0], "length_ms": 850, "level_db": -1.5,
                 "stage": live(crush=0.5, booth_mix=0.10, low_db=3.0, drive=2.4)},
        "snare": {"model": "layered_snare", "seed": 1402, "head_seed": 1402, "f0_hz": 208.0, "glide": 0.12, "glide_ms": 15.0,
                  "fade_db_s": 120.0, "ratios": [1.0, 1.81, 2.33, 3.0], "gains_db": [0, -5, -8, -11], "overtone_fade": 1.0,
                  "skin_modes": 90, "skin_db": -12.0, "skin_top_hz": 7000.0, "skin_fade_db_s": [110, 230],
                  "stick_level": 0.65, "stick_ms": 1.6, "stick_hz": [1500.0, 10000.0], "wire_level": 0.7,
                  "wire_hold_ms": 42.0, "wire_ms": 55.0, "wire_hz": [1800.0, 11500.0], "synth_hz": 182.0, "synth_ms": 70.0,
                  "synth_noise_hz": [900.0, 9000.0], "synth_level": 0.35, "length_ms": 900, "level_db": -3.0,
                  "stage": live(crush=0.5, booth_mix=0.24, drive=2.2)},
        "rim": {"model": "cross_stick", "seed": 1403, "wood_seed": 1403, "contact_ms": 0.25, "bounce_ms": 2.4,
                "bounce_level": 0.3, "stick_hz": [590.0, 1260.0, 1890.0, 3050.0], "stick_db": [-5, 0, -2, -6],
                "stick_modes": 45, "crowd_db": -17.0, "stick_ms": 25.0, "damping_hz": 1600.0,
                "shell_hz": [215.0, 352.0, 490.0], "shell_db": [0, -4, -8], "shell_ms": [34.0, 22.0, 15.0],
                "body_level": 0.5, "click_level": 0.25, "wire_level": 0.05, "wire_ms": 50.0, "length_ms": 500,
                "level_db": -7.0, "stage": live(booth_mix=0.18)},
        "tom-1": tom(1404, 152.0, 50.0, 1700),
        "tom-2": tom(1405, 118.0, 44.0, 1800),
        "tom-floor": tom(1406, 78.0, 38.0, 2000),
        "hat-closed": {**HAT, "seed": 1407, "modes": 300, "tilt_db": [-20, -17, -10, -4, 0, -3],
                       "fade_db_s": [130, 145, 155, 170, 195, 250], "tick_level": 1.4, "splash_level": 0.5,
                       "splash_ms": 8.0, "wash_level": 0.4, "wash_ms": 34.0, "length_ms": 450, "level_db": -13.0,
                       "stage": live(crush=0.1, low_db=0.0, attack_db=0.5, booth_mix=0.08, drive=1.2, lp_hz=15500.0)},
        "hat-open": {**HAT, "seed": 1408, "modes": 460, "tilt_db": [-19, -15, -7, -2, 0, -3],
                     "fade_db_s": [30, 34, 38, 44, 54, 82], "tick_level": 1.1, "splash_level": 0.5, "splash_ms": 19.0,
                     "wash_level": 0.5, "wash_ms": 190.0, "length_ms": 1500, "level_db": -14.5,
                     "stage": live(crush=0.1, low_db=0.0, attack_db=0.5, booth_mix=0.08, drive=1.2, lp_hz=15500.0)},
        "ride": {"model": "bronze_cymbal", "seed": 1409, "metal_seed": 78, "modes": 560, "lo_hz": 320.0, "hi_hz": 15000.0,
                 "tilt_hz": [320, 500, 1000, 2200, 3600, 5500, 8000, 15000], "tilt_db": [-8, -3, -5, -3, 0, -2, -2, -7],
                 "fade_db_s": [17, 15, 14, 15, 18, 30, 46, 84], "spread_db": 6.0, "tick_level": 6.0, "splash_level": 1.3,
                 "splash_ms": 15.0, "wash_level": 0.12, "wash_ms": 250.0, "length_ms": 2600, "level_db": -12.0,
                 "stage": live(crush=0.1, low_db=0.0, attack_db=0.0, booth_mix=0.08, drive=1.2, lp_hz=14500.0)},
        "crash": {"model": "bronze_crash", "seed": 1410, "metal_seed": 79, "modes": 740, "lo_hz": 300.0, "hi_hz": 16000.0,
                  "tilt_hz": [300, 700, 1600, 3500, 6500, 10000, 16000], "tilt_db": [-11, -7, -5, 0, 0, -2, -8],
                  "fade_db_s": [23, 22, 21, 25, 32, 44, 74], "bloom_ms": [2, 4, 10, 22, 28, 32, 34], "spread_db": 5.0,
                  "strike_level": 0.6, "wash_level": 0.35, "wash_ms": 360.0, "length_ms": 3200, "level_db": -9.0,
                  "stage": live(crush=0.1, low_db=0.0, attack_db=0.0, booth_mix=0.08, drive=1.3, lp_hz=15000.0)},
        "tambourine": {"model": "jingles", "seed": 1411, "metal_seed": 80, "pairs": 9, "lo_hz": 3800.0, "hi_hz": 13500.0,
                       "rattle_ms": 34.0, "gap_ms": 8.0, "ring_ms": 34.0, "hand_level": 0.35, "length_ms": 600,
                       "level_db": -12.5, "stage": live(crush=0.15, low_db=0.0, attack_db=0.0, booth_mix=0.10, drive=1.3, lp_hz=15000.0)},
        "shaker": {"model": "bead_shaker", "seed": 1412, "band_hz": [4000.0, 11500.0], "swell_ms": 26.0,
                   "decay_ms": 20.0, "grains_per_s": 3200.0, "length_ms": 260, "level_db": -14.5,
                   "stage": live(crush=0.1, low_db=0.0, attack_db=0.0, booth_mix=0.08, drive=1.2, lp_hz=15000.0)},
    },
    "chokes": {"hat-closed": "hats", "hat-open": "hats"},
    "drift": {"tune_pct": 0.3, "decay_pct": 5.0},
    "groove": {"tempo": 136.0, "swing": 0.5, "lay_back_ms": 0.0, "velocity_jitter": 0.06, "seed": 14},
}
KIT = Kit(RECIPE, bright_room_stage)


# An original 12-bar groove (not taken from any song): sound -> [(step, velocity)].
def groove_bars():
    roll = {"tom-floor": [(s, v) for s, v in ((0, .9), (2, .55), (3, .7), (6, .8), (8, .9), (10, .55), (11, .7), (14, .8))]}
    hats = [(s, .9 if s % 4 == 0 else .55) for s in range(0, 16, 2)]
    ride = [(s, .9 if s % 4 == 0 else .55) for s in range(0, 16, 2)]
    tamb = {"tambourine": [(4, .9), (12, .9), (6, .4), (14, .4)]}
    shake = {"shaker": [(s, .8 if s % 4 == 2 else .45) for s in range(16)]}
    a = {**roll, "kick": [(0, 1), (8, .9)], "snare": [(4, 1), (12, 1)]}
    b = {"kick": [(0, 1), (3, .6), (8, .95), (10, .7)], "snare": [(4, 1), (12, 1), (15, .3)], "hat-closed": hats[:7],
         "hat-open": [(14, .8)], **tamb}
    c = {"kick": [(0, 1), (6, .7), (8, .95)], "snare": [(4, 1), (12, 1)], "ride": ride, **tamb, **shake}
    quiet = {"kick": [(0, 1), (8, .8), (10, .6)], "rim": [(4, .9), (12, .9)], "hat-closed": hats, **shake}
    fill = {"kick": [(0, 1), (8, .9)], "snare": [(4, 1), (6, .5), (7, .6), (8, .8)], "tom-1": [(9, .8), (10, .9)],
            "tom-2": [(11, .8), (12, .95)], "tom-floor": [(13, .8), (14, 1), (15, .8)]}
    return [{**a, "crash": [(0, .8)]}, a, {**a, **tamb}, fill, {**b, "crash": [(0, .9)]}, b, quiet, quiet,
            {**c, "crash": [(0, 1)]}, c, c, fill, {"kick": [(0, 1)], "crash": [(0, 1)], "tom-floor": [(0, .8)]}]


def main():
    out = Path(sys.argv[1] if len(sys.argv) > 1 else "out_a4")
    print(json.dumps(KIT.write(out, "A4 indie live", groove_bars(), "drums without cymbals and shakers",
                               ("kick", "snare", "rim", "tom-1", "tom-2", "tom-floor")), indent=2))


if __name__ == "__main__":
    main()
