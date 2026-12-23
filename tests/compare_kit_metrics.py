"""Test T3: the C++ Kit Factory's renders must measure like the Python reference's.

Usage: python tests/compare_kit_metrics.py <reference.json> <cpp.json>

The analog models use different random number generators in the two renderers, so
their noise is never sample-identical (the acoustic models of the new A3 are, to
the last bit but one). What must match is how each sound measures: level, length,
how fast it dies away, and its brightness. Round robin 1 has no drift and gets
tight limits; round robins 2 to 4 drift in tuning and decay on purpose, so their
limits are wider.
"""
import json
import sys

TIGHT = {"decay_ms": (10, 0.10), "centroid": 0.08, "end_db": 6.0}
LOOSE = {"decay_ms": (15, 0.20), "centroid": 0.15, "end_db": 8.0}


def within(a, b, absolute, relative):
    return abs(a - b) <= max(absolute, relative * abs(b))


def main():
    ref = json.load(open(sys.argv[1]))
    cpp = json.load(open(sys.argv[2]))
    failures = []
    rows = []
    for key in sorted(ref):
        if key not in cpp:
            failures.append(f"{key}: missing from the C++ renders")
            continue
        r, c = ref[key], cpp[key]
        lim = TIGHT if key.endswith("-rr1") else LOOSE
        checks = {
            "peak": abs(r["peak_dbfs"] - c["peak_dbfs"]) <= 0.1,
            "length": r["length_ms"] == c["length_ms"],
            "decay": within(c["decay_to_-40dB_ms"], r["decay_to_-40dB_ms"], *lim["decay_ms"]),
            "brightness": within(c["spectral_centroid_hz"], r["spectral_centroid_hz"], 0, lim["centroid"]),
            "end level": abs(r["level_at_end_db"] - c["level_at_end_db"]) <= lim["end_db"],
        }
        bad = [name for name, ok in checks.items() if not ok]
        rows.append(f"{key:34} decay {r['decay_to_-40dB_ms']:>5}/{c['decay_to_-40dB_ms']:<5} ms  "
                    f"centroid {r['spectral_centroid_hz']:>6}/{c['spectral_centroid_hz']:<6} Hz  "
                    f"end {r['level_at_end_db']:>6}/{c['level_at_end_db']:<6} dB  "
                    f"{'ok' if not bad else 'FAIL: ' + ', '.join(bad)}")
        if bad:
            failures.append(f"{key}: {', '.join(bad)}")
    extra = sorted(set(cpp) - set(ref))
    for key in extra:
        failures.append(f"{key}: rendered by C++ but not by the reference")

    print("reference / C++")
    print("\n".join(rows))
    if failures:
        print("\nT3 FAILED:\n  " + "\n  ".join(failures))
        sys.exit(1)
    print(f"\nT3 passed: {len(rows)} renders match the Python reference.")


if __name__ == "__main__":
    main()
