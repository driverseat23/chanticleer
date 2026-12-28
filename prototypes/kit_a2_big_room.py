"""Chanticleer prototype: kit A2 "Big room" (pounding, claustrophobic darkwave).

In the spirit of The Cure's "Pornography": a kit in a big hard room with nothing
to soften it, the far microphones crushed by a compressor until the room roars,
long low toms at the front, and a slow flanger on the cymbals.
Everything is generated from oscillators and noise; no samples are used,
and the demo groove is original.

Usage: python prototypes/kit_a2_big_room.py [out_dir]
"""
import json
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).parent))
from darkwave_parts import Kit, live_room_stage  # noqa: E402


def big(**changes):
    return {"crush": 0.45, "room_mix": 0.40, "room_s": 1.3, "squash": 0.75, "flange_mix": 0.0, "flange_hz": 0.23,
            "drive": 2.2, "lp_hz": 9500.0, **changes}


def tom(seed, f0, fade, length):
    return {"model": "drum_head", "seed": seed, "head_seed": seed, "f0_hz": f0, "glide": 0.32, "glide_ms": 55.0,
            "fade_db_s": fade, "ratios": [1.0, 1.5, 2.02, 2.58], "gains_db": [0, -7, -11, -15], "overtone_fade": 2.2,
            "skin_modes": 90, "skin_db": -14.0, "skin_top_hz": 4800.0, "skin_fade_db_s": [80, 240],
            "stick_level": 0.5, "stick_ms": 2.4, "stick_hz": [1000.0, 8000.0], "length_ms": length, "level_db": -3.5,
            "stage": big()}


HAT = {"model": "bronze_cymbal", "metal_seed": 74, "lo_hz": 380.0, "hi_hz": 14500.0,
       "tilt_hz": [380, 1000, 2600, 5000, 9000, 14500], "spread_db": 4.5}

RECIPE = {
    "sounds": {
        "kick": {"model": "drum_head", "seed": 1201, "head_seed": 1201, "f0_hz": 55.0, "glide": 0.65, "glide_ms": 24.0,
                 "fade_db_s": 66.0, "ratios": [1.0, 1.65, 2.4, 3.2], "gains_db": [0, -4, -9, -14], "overtone_fade": 1.5,
                 "skin_modes": 80, "skin_db": -20.0, "skin_top_hz": 4600.0, "skin_fade_db_s": [110, 260],
                 "stick_level": 0.55, "stick_ms": 3.0, "stick_hz": [1300.0, 5500.0], "length_ms": 1700, "level_db": -1.5,
                 "stage": big(room_mix=0.24, drive=2.6)},
        "snare": {"model": "wired_snare", "seed": 1202, "head_seed": 1202, "f0_hz": 178.0, "glide": 0.13, "glide_ms": 18.0,
                  "fade_db_s": 105.0, "ratios": [1.0, 1.78, 2.3, 2.94], "gains_db": [0, -5, -9, -12], "overtone_fade": 1.0,
                  "skin_modes": 90, "skin_db": -12.0, "skin_top_hz": 6000.0, "skin_fade_db_s": [100, 220],
                  "stick_level": 0.6, "stick_ms": 2.0, "stick_hz": [1300.0, 8500.0], "wire_level": 0.68,
                  "wire_hold_ms": 50.0, "wire_ms": 65.0, "wire_hz": [1500.0, 9500.0], "length_ms": 1900, "level_db": -3.0,
                  "stage": big(room_mix=0.48, drive=2.5)},
        "tom-1": tom(1203, 131.0, 40.0, 2300),
        "tom-2": tom(1204, 103.0, 36.0, 2400),
        "tom-3": tom(1205, 82.0, 32.0, 2500),
        "tom-floor": tom(1206, 60.0, 28.0, 2700),
        "hat-closed": {**HAT, "seed": 1207, "modes": 300, "tilt_db": [-19, -16, -9, -3, 0, -4],
                       "fade_db_s": [110, 125, 135, 150, 180, 240], "tick_level": 1.3, "splash_level": 0.5,
                       "splash_ms": 9.0, "wash_level": 0.4, "wash_ms": 40.0, "length_ms": 800, "level_db": -13.0,
                       "stage": big(crush=0.15, room_mix=0.10, room_s=0.8, drive=1.4, lp_hz=12500.0)},
        "hat-open": {**HAT, "seed": 1208, "modes": 460, "tilt_db": [-18, -14, -7, -2, 0, -4],
                     "fade_db_s": [26, 29, 33, 38, 48, 78], "tick_level": 1.0, "splash_level": 0.5, "splash_ms": 20.0,
                     "wash_level": 0.5, "wash_ms": 220.0, "length_ms": 1900, "level_db": -14.5,
                     "stage": big(crush=0.15, room_mix=0.12, room_s=1.0, flange_mix=0.55, drive=1.4, lp_hz=12500.0)},
        "ride": {"model": "bronze_cymbal", "seed": 1209, "metal_seed": 75, "modes": 560, "lo_hz": 300.0, "hi_hz": 13500.0,
                 "tilt_hz": [300, 500, 1000, 2200, 3600, 5500, 8000, 13500], "tilt_db": [-7, -2, -4, -3, 0, -3, -3, -8],
                 "fade_db_s": [16, 14, 13, 14, 17, 30, 48, 88], "spread_db": 6.0, "tick_level": 5.5, "splash_level": 1.3,
                 "splash_ms": 16.0, "wash_level": 0.12, "wash_ms": 250.0, "length_ms": 3000, "level_db": -12.0,
                 "stage": big(crush=0.15, room_mix=0.12, flange_mix=0.4, drive=1.4, lp_hz=11500.0)},
        "crash": {"model": "bronze_crash", "seed": 1210, "metal_seed": 76, "modes": 760, "lo_hz": 260.0, "hi_hz": 14500.0,
                  "tilt_hz": [260, 700, 1600, 3500, 6500, 10000, 14500], "tilt_db": [-10, -6, -5, 0, 0, -3, -9],
                  "fade_db_s": [19, 19, 18, 23, 30, 42, 72], "bloom_ms": [2, 4, 12, 26, 32, 36, 40], "spread_db": 5.0,
                  "strike_level": 0.6, "wash_level": 0.35, "wash_ms": 420.0, "length_ms": 4000, "level_db": -8.5,
                  "stage": big(crush=0.15, room_mix=0.18, room_s=1.6, flange_mix=0.6, flange_hz=0.17, drive=1.5, lp_hz=12000.0)},
    },
    "chokes": {"hat-closed": "hats", "hat-open": "hats"},
    "drift": {"tune_pct": 0.25, "decay_pct": 5.0},
    "groove": {"tempo": 108.0, "swing": 0.5, "lay_back_ms": 0.0, "velocity_jitter": 0.05, "seed": 12},
}
KIT = Kit(RECIPE, live_room_stage)


# An original 8-bar groove (not taken from any song): sound -> [(step, velocity)].
def groove_bars():
    pound = {"tom-floor": [(s, .95 if s % 4 == 0 else .65) for s in (0, 2, 3, 6, 8, 10, 11, 14)]}
    a = {**pound, "kick": [(0, 1), (8, .95)], "snare": [(4, 1), (12, 1)]}
    b = {**pound, "kick": [(0, 1), (6, .7), (8, .95)], "snare": [(4, 1), (12, 1)], "tom-2": [(14, .8), (15, .7)]}
    ride = [(s, .9 if s % 4 == 0 else .5) for s in range(0, 16, 2)]
    c = {"kick": [(0, 1), (7, .7), (8, .95)], "snare": [(4, 1), (12, 1)], "ride": ride, "tom-3": [(10, .8), (11, .7)],
         "tom-floor": [(14, .9), (15, .7)]}
    d = {"kick": [(0, 1), (8, .95), (10, .7)], "snare": [(4, 1), (12, 1)],
         "hat-closed": [(s, .9 if s % 4 == 0 else .55) for s in range(0, 14, 2)], "hat-open": [(14, .85)]}
    fill = {"kick": [(0, 1), (8, .9)], "snare": [(4, 1)], "tom-1": [(6, .9), (7, .7), (8, .95)], "tom-2": [(9, .8), (10, .95)],
            "tom-3": [(11, .8), (12, 1)], "tom-floor": [(13, .85), (14, 1), (15, .9)]}
    return [{**a, "crash": [(0, .8)]}, b, a, fill, {**c, "crash": [(0, 1)]}, d, c, fill, {"kick": [(0, 1)], "tom-floor": [(0, 1)], "crash": [(0, 1)]}]


def main():
    out = Path(sys.argv[1] if len(sys.argv) > 1 else "out_a2")
    print(json.dumps(KIT.write(out, "A2 big room", groove_bars(), "drums without cymbals",
                               ("kick", "snare", "tom-1", "tom-2", "tom-3", "tom-floor")), indent=2))


if __name__ == "__main__":
    main()
