"""Render Chanticleer kits from recipe files (format v1).

Usage: python prototypes/render_recipes.py [recipes_dir] [out_dir] [--round-robins]

Reads every kit.json under recipes/, renders each pad's recipe to a
48 kHz / 24-bit WAV, and prints a SHA-256 per file so renders can be
compared across machines (test T2). Rendered audio goes to out/, which
Git ignores. This is the Python reference; the C++ Kit Factory must
produce the same sounds from the same recipes.
"""
import hashlib
import json
import sys
from pathlib import Path

import numpy as np

HERE = Path(__file__).parent
sys.path.insert(0, str(HERE))
import kit_a3_analog_box as a3v1  # noqa: E402
import kit_a3_v2 as a3v2  # noqa: E402
import kit_a3_grey_cathedral as a3n  # noqa: E402
import kit_b1_dusty_break as b1  # noqa: E402
import kit_c1_broken_toy as c1  # noqa: E402
import kit_c2_soft_bounce as c2  # noqa: E402
import kit_c3_crooked_swing as c3  # noqa: E402
import kit_c4_moon_haze as c4  # noqa: E402
import darkwave_parts as dark  # noqa: E402
import triphop_parts as trip  # noqa: E402

SR = a3v1.SR


def rng_for(recipe, round_robin):
    # Format v1 rule: round robin k uses seed + 1000 * k
    return np.random.default_rng(recipe["seed"] + 1000 * round_robin)


def finish_simple(x, rng):
    x = x + a3v1.hiss(len(x), rng)
    fade = int(0.005 * SR)
    x[-fade:] *= np.linspace(1, 0, fade)
    return x / np.max(np.abs(x)) * 10 ** (-1 / 20)


def render_analog_v1(r, k):
    rng = rng_for(r, k)
    x = a3v1.MODELS[r["model"]](r["params"], rng)
    return finish_simple(x, rng)


def render_pinged(r, k):
    rng = rng_for(r, k)
    p = dict(r["params"])
    if k == 0:
        p.update(_tune=1, _decay=1, _pulse=1)
    else:
        d = r["variations"]["drift"]
        p.update(_tune=1 + rng.normal(0, d["tune_pct"] / 100),
                 _decay=1 + rng.normal(0, d["decay_pct"] / 100),
                 _pulse=1 + rng.normal(0, d["pulse_pct"] / 100))
    return a3v2.kick(p, rng) if r["model"].endswith("kick") else a3v2.rim(p, rng)


def render_modal(r, k):
    rng = rng_for(r, k)
    p = r["params"]
    vel = p["velocity"]
    if r["model"] == "modal_kick":
        x = b1.modal_drum(p, vel, rng)
    elif r["model"] == "modal_snare":
        x = b1.snare(p, vel, rng)
    else:
        x = b1.hat(p, vel, rng, open_hat=p["open"])
    stages = {s["stage"]: s for s in r["chain"]}
    R = {"room": stages["room"], "vinyl": stages["vinyl"], "sampler": stages["sampler"]}
    x = np.concatenate([x, np.zeros(int(0.3 * SR))])
    x = b1.studio_and_vinyl(x, R, rng, stages["vinyl"]["crackle_scale"])
    x = b1.sampler(x, R, stages["sampler"]["slow_factor"])
    return b1.finish(x)


PROTOTYPE_MODELS = {
    "punch_kick": c1.kick, "sub_808": c1.bass_808, "burst_snare": c1.snare,
    "finger_snap": c1.snap, "fm_hat": c1.hat, "music_box": c1.toy_bell,
    "mouth_pop": c1.pop, "rubber_squeak": c1.squeak,
    "body_clap": c2.clap, "bead_shaker": c2.shaker, "nylon_string": c2.nylon,
    "wood_knock": c2.knock,
    "jazz_kick": c3.jazz_kick, "jazz_snare": c3.jazz_snare, "brush_sweep": c3.brush,
    "stick_click": c3.stick, "bronze_cymbal": c3.cymbal, "upright_piano": c3.piano,
    "muted_trumpet": c3.wah,
    "bronze_hat": c4.open_hat, "glass_bell": c4.glass, "water_drop": c4.drop,
    "reverse_swell": c4.swell,
    "drum_head": a3n.drum, "wired_snare": a3n.snare, "bronze_crash": a3n.crash,
    "wind_chimes": a3n.chimes,
    "sub_drum": trip.sub_drum, "struck_wood": trip.struck_wood, "jingles": trip.jingles,
    "circuit_808": trip.circuit_808, "cross_stick": trip.cross_stick,
}
PROTOTYPE_STAGES = {
    "toy": c1.toy_stage, "warm_tape": c2.tape_stage, "chop": c3.chop_stage,
    "old_record": c3.record_stage, "haze": c4.haze_stage,
    "gated_hall": a3n.hall_stage,
    "dusty_sampler": trip.dusty_stage, "blown_amp": trip.amp_stage, "dub_desk": trip.dub_stage,
    "close_mics": dark.close_stage, "live_room": dark.live_room_stage,
}


def render_prototype(r, k):
    stages = [(PROTOTYPE_STAGES[s["stage"]], s) for s in r["chain"]]
    return c1.render_hit(PROTOTYPE_MODELS[r["model"]], r["params"], r["seed"],
                         r["variations"]["drift"], stages, k)


RENDERERS = {
    "analog_snare": render_analog_v1, "analog_hat": render_analog_v1,
    "analog_kick": render_analog_v1, "analog_rim": render_analog_v1,
    "pinged_resonator_kick": render_pinged, "pinged_resonator_rim": render_pinged,
    "modal_kick": render_modal, "modal_snare": render_modal, "modal_hat": render_modal,
    **{model: render_prototype for model in PROTOTYPE_MODELS},
}


def main():
    args = [a for a in sys.argv[1:] if not a.startswith("--")]
    recipes = Path(args[0]) if args else HERE.parent / "recipes"
    out = Path(args[1]) if len(args) > 1 else HERE.parent / "out"
    all_rr = "--round-robins" in sys.argv
    report = {}
    for kit_file in sorted(recipes.rglob("kit.json")):
        kit = json.loads(kit_file.read_text())
        kit_out = out / kit["id"]
        kit_out.mkdir(parents=True, exist_ok=True)
        for pad in kit["pads"]:
            r = json.loads((kit_file.parent / pad["recipe"]).read_text())
            rr = r["variations"].get("round_robins", 1) if all_rr else 1
            for k in range(rr):
                x = RENDERERS[r["model"]](r, k)
                path = kit_out / f"{pad['pad']}-rr{k + 1}.wav"
                a3v1.write_wav24(path, x)
                report[str(path.relative_to(out))] = hashlib.sha256(path.read_bytes()).hexdigest()[:16]
    print(json.dumps(report, indent=2))


if __name__ == "__main__":
    main()
