"""Chanticleer prototype: kit B3 "Blown amp" (crunchy, pumping trip-hop).

A real-sounding drum kit played back through a small practice amp turned up too
far, then squashed by a compressor so that the room breathes after every hit.
Everything is generated from oscillators and noise; no samples are used,
and the demo groove is original.

Usage: python prototypes/kit_b3_blown_amp.py [out_dir]
"""
import json
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).parent))
from triphop_parts import Kit, amp_stage  # noqa: E402


def amp(**changes):
    return {"drive": 5.0, "speaker_hz": 5200.0, "room_mix": 0.30, "room_ms": 95.0, "clean_low": 0.0,
            "attack_ms": 2.5, "release_ms": 170.0, "squash": 0.6, **changes}


def tom(seed, f0, fade, length):
    return {"model": "drum_head", "seed": seed, "head_seed": seed, "f0_hz": f0, "glide": 0.22, "glide_ms": 45.0,
            "fade_db_s": fade, "ratios": [1.0, 1.54, 2.08, 2.66], "gains_db": [0, -8, -12, -16],
            "overtone_fade": 2.2, "skin_modes": 90, "skin_db": -14.0, "skin_top_hz": 5000.0,
            "skin_fade_db_s": [90, 240], "stick_level": 0.45, "stick_ms": 2.2, "stick_hz": [1000.0, 8000.0],
            "length_ms": length, "level_db": -5.0, "stage": amp(drive=4.0, clean_low=0.45, squash=0.5)}


HAT = {"model": "bronze_cymbal", "metal_seed": 93, "lo_hz": 380.0, "hi_hz": 14000.0,
       "tilt_hz": [380, 1000, 2600, 5000, 9000, 14000], "spread_db": 4.5}

RECIPE = {
    "sounds": {
        "kick": {"model": "drum_head", "seed": 2301, "head_seed": 2301, "f0_hz": 60.0, "glide": 0.5, "glide_ms": 20.0,
                 "fade_db_s": 78.0, "ratios": [1.0, 1.7, 2.5, 3.4], "gains_db": [0, -6, -12, -16],
                 "overtone_fade": 1.5, "skin_modes": 80, "skin_db": -19.0, "skin_top_hz": 5000.0,
                 "skin_fade_db_s": [110, 250], "stick_level": 0.55, "stick_ms": 3.0, "stick_hz": [1200.0, 5500.0],
                 "length_ms": 900, "level_db": -1.5, "stage": amp(clean_low=0.85, squash=0.45, room_mix=0.18)},
        "snare": {"model": "wired_snare", "seed": 2302, "head_seed": 2302, "f0_hz": 196.0, "glide": 0.12,
                  "glide_ms": 16.0, "fade_db_s": 115.0, "ratios": [1.0, 1.8, 2.31, 2.97], "gains_db": [0, -5, -8, -11],
                  "overtone_fade": 1.0, "skin_modes": 90, "skin_db": -12.0, "skin_top_hz": 6500.0,
                  "skin_fade_db_s": [100, 220], "stick_level": 0.6, "stick_ms": 1.8, "stick_hz": [1300.0, 9000.0],
                  "wire_level": 0.7, "wire_hold_ms": 40.0, "wire_ms": 60.0, "wire_hz": [1500.0, 9500.0],
                  "length_ms": 1100, "level_db": -3.0, "stage": amp(clean_low=0.25, speaker_hz=5800.0)},
        "rim": {"model": "struck_wood", "seed": 2303, "wood_seed": 2303, "modes_hz": [430.0, 905.0, 1620.0, 2580.0],
                "gains_db": [-6, 0, -1, -6], "decay_ms": [28.0, 22.0, 15.0, 9.0], "grain_hz": [2800.0, 9000.0],
                "grain_db": -19.0, "grain_ms": 5.0, "click_level": 0.4, "length_ms": 600, "level_db": -8.0,
                "stage": amp(drive=3.5, squash=0.45)},
        "hat-closed": {**HAT, "seed": 2304, "modes": 300, "tilt_db": [-14, -13, -6, -2, 0, -4],
                       "fade_db_s": [120, 130, 140, 160, 190, 250], "tick_level": 1.2, "splash_level": 0.5,
                       "splash_ms": 9.0, "wash_level": 0.4, "wash_ms": 36.0, "length_ms": 500, "level_db": -13.0,
                       "stage": amp(drive=2.6, speaker_hz=8000.0, room_mix=0.16, squash=0.4)},
        "hat-open": {**HAT, "seed": 2305, "modes": 440, "tilt_db": [-19, -15, -6, -1, 0, -4],
                     "fade_db_s": [26, 30, 34, 40, 50, 80], "tick_level": 1.0, "splash_level": 0.5,
                     "splash_ms": 20.0, "wash_level": 0.5, "wash_ms": 200.0, "length_ms": 1600, "level_db": -14.5,
                     "stage": amp(drive=2.6, speaker_hz=8000.0, room_mix=0.16, squash=0.4)},
        "crash": {"model": "bronze_crash", "seed": 2306, "metal_seed": 94, "modes": 700, "lo_hz": 280.0,
                  "hi_hz": 14000.0, "tilt_hz": [280, 700, 1600, 3500, 6500, 10000, 14000],
                  "tilt_db": [-8, -5, -4, 0, 0, -3, -9], "fade_db_s": [24, 24, 22, 27, 34, 46, 75],
                  "bloom_ms": [2, 4, 10, 22, 28, 32, 36], "spread_db": 5.0, "strike_level": 0.6, "wash_level": 0.35,
                  "wash_ms": 350.0, "length_ms": 3200, "level_db": -9.5,
                  "stage": amp(drive=2.4, speaker_hz=7500.0, room_mix=0.18, release_ms=320.0, squash=0.5)},
        "ride": {"model": "bronze_cymbal", "seed": 2307, "metal_seed": 95, "modes": 520, "lo_hz": 300.0,
                 "hi_hz": 13000.0, "tilt_hz": [300, 500, 1000, 2200, 3600, 5500, 8000, 13000],
                 "tilt_db": [-4, 0, -3, -2, 0, -3, -3, -8], "fade_db_s": [18, 16, 15, 16, 19, 32, 50, 90],
                 "spread_db": 6.0, "tick_level": 5.5, "splash_level": 1.3, "splash_ms": 16.0, "wash_level": 0.12,
                 "wash_ms": 240.0, "length_ms": 2400, "level_db": -12.5,
                 "stage": amp(drive=2.2, speaker_hz=7500.0, room_mix=0.16, squash=0.35)},
        "tambourine": {"model": "jingles", "seed": 2308, "metal_seed": 96, "pairs": 8, "lo_hz": 3200.0,
                       "hi_hz": 11500.0, "rattle_ms": 38.0, "gap_ms": 9.0, "ring_ms": 32.0, "hand_level": 0.35,
                       "length_ms": 700, "level_db": -13.0,
                       "stage": amp(drive=2.0, speaker_hz=8500.0, room_mix=0.16, squash=0.35)},
        "tom-1": tom(2309, 138.0, 52.0, 1300),
        "tom-floor": tom(2310, 82.0, 42.0, 1600),
    },
    "chokes": {"hat-closed": "hats", "hat-open": "hats"},
    "drift": {"tune_pct": 0.3, "decay_pct": 5.0},
    "groove": {"tempo": 92.0, "swing": 0.57, "lay_back_ms": 10.0, "velocity_jitter": 0.07, "seed": 23},
}
KIT = Kit(RECIPE, amp_stage)


# An original 8-bar groove (not taken from any song): sound -> [(step, velocity)].
def groove_bars():
    hats = [(s, .9 if s % 4 == 0 else .55) for s in range(0, 16, 2)]
    ride = [(s, .9 if s % 4 == 0 else .55) for s in range(0, 16, 2)]
    tamb = {"tambourine": [(4, .8), (12, .9)]}
    a = {"kick": [(0, 1), (2, .6), (9, .7), (10, .95)], "snare": [(4, 1), (7, .25), (12, 1)], "hat-closed": hats}
    b = {"kick": [(0, 1), (6, .8), (10, .9)], "snare": [(4, 1), (12, 1), (14, .25), (15, .3)],
         "hat-closed": hats[:5] + [(12, .9)], "hat-open": [(10, .8)], "rim": [(3, .5)]}
    c = {**a, "hat-closed": [], "ride": ride, **tamb}
    fill = {"kick": [(0, 1), (8, .8)], "snare": [(4, 1), (8, .6), (9, .8)], "ride": ride[:4],
            "tom-1": [(10, .9), (11, .75), (12, .6)], "tom-floor": [(13, .85), (14, .95), (15, .7)]}
    return [{**a, "crash": [(0, .8)]}, b, a, {**b, "tom-floor": [(14, .8), (15, .6)]},
            {**c, "crash": [(0, 1)]}, {**c, "kick": b["kick"]}, c, fill, {"kick": [(0, 1)], "crash": [(0, 1)]}]


def main():
    out = Path(sys.argv[1] if len(sys.argv) > 1 else "out_b3")
    print(json.dumps(KIT.write(out, "B3 blown amp", groove_bars(), "drums without cymbals",
                               ("kick", "snare", "rim", "tom-1", "tom-floor")), indent=2))


if __name__ == "__main__":
    main()
