"""Measure the Python reference renders, for comparison with the C++ Kit Factory (test T3).

Usage: python prototypes/reference_metrics.py <kit id> <out.json>

Renders every round robin of every pad in the kit with the reference renderer
(render_recipes.py) and writes the same measurements the C++ tool writes,
keyed "<kit id>/<pad>-rr<k>". No audio is written.
"""
import json
import sys
from pathlib import Path

HERE = Path(__file__).parent
sys.path.insert(0, str(HERE))
import kit_a3_analog_box as a3v1  # noqa: E402
import render_recipes as rr  # noqa: E402


def main():
    kit_id, out_path = sys.argv[1], Path(sys.argv[2])
    report = {}
    for kit_file in sorted((HERE.parent / "recipes").rglob("kit.json")):
        kit = json.loads(kit_file.read_text())
        if kit["id"] != kit_id:
            continue
        for pad in kit["pads"]:
            r = json.loads((kit_file.parent / pad["recipe"]).read_text())
            for k in range(r["variations"].get("round_robins", 1)):
                x = rr.RENDERERS[r["model"]](r, k)
                report[f"{kit_id}/{pad['pad']}-rr{k + 1}"] = a3v1.metrics(x)
    if not report:
        sys.exit(f"No kit with id {kit_id}")
    out_path.write_text(json.dumps(report, indent=2))
    print(json.dumps(report, indent=2))


if __name__ == "__main__":
    main()
