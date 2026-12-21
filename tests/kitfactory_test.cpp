// Tests for the Kit Factory: filter design, determinism (test T2) and the
// basic shape of each A3 sound.

#include "chanticleer/kitfactory/Models.h"

#include <cmath>
#include <cstdio>

using namespace chanticleer::kitfactory;

namespace
{
int failures = 0;

void check (bool condition, const char* what)
{
    if (! condition)
    {
        std::printf ("FAIL: %s\n", what);
        ++failures;
    }
}

bool near (double a, double b, double tolerance) { return std::abs (a - b) <= tolerance; }

const double halfPower = 1.0 / std::sqrt (2.0);

Recipe kickA3()
{
    Recipe r;
    r.id = "a3-analog-box/kick"; r.pad = "kick"; r.model = "pinged_resonator_kick"; r.seed = 1100;
    r.numbers = { { "base_hz", 48.0 }, { "pitch_depth", 1.4 }, { "decay_ms", 110.0 }, { "pulse_ms", 1.0 },
                  { "tick_mix", 0.15 }, { "drive", 1.8 }, { "bias", 0.15 }, { "lp_hz", 9000.0 }, { "length_ms", 700.0 } };
    r.roundRobins = 4;
    r.drift = Drift { 1.0, 4.0, 5.0 };
    return r;
}

Recipe snareA3()
{
    Recipe r;
    r.id = "a3-analog-box/snare"; r.pad = "snare"; r.model = "analog_snare"; r.seed = 2;
    r.numbers = { { "tone_decay_ms", 55.0 }, { "tone_level", 0.55 }, { "noise_hp_hz", 1500.0 }, { "noise_lp_hz", 7500.0 },
                  { "noise_decay_ms", 90.0 }, { "noise_level", 0.9 }, { "drive", 1.3 }, { "length_ms", 550.0 } };
    r.lists = { { "tone_hz", { 185.0, 330.0 } } };
    return r;
}

Recipe hatA3()
{
    Recipe r;
    r.id = "a3-analog-box/hat-closed"; r.pad = "hat-closed"; r.model = "analog_hat"; r.seed = 4;
    r.numbers = { { "hp_hz", 7200.0 }, { "decay_ms", 38.0 }, { "metal_mix", 0.35 }, { "length_ms", 200.0 } };
    return r;
}

Recipe rimA3()
{
    Recipe r;
    r.id = "a3-analog-box/rim"; r.pad = "rim"; r.model = "pinged_resonator_rim"; r.seed = 1300;
    r.numbers = { { "pulse_ms", 0.4 }, { "hp_hz", 250.0 }, { "drive", 5.0 }, { "bias", 0.25 }, { "gate_ms", 12.0 },
                  { "stick_noise", 0.15 }, { "lp_hz", 11000.0 }, { "length_ms", 200.0 } };
    r.lists = { { "res_hz", { 480.0, 1700.0 } }, { "res_decay_ms", { 25.0, 18.0 } }, { "res_mix", { 1.0, 0.6 } } };
    r.drift = Drift { 1.0, 4.0, 5.0 };
    return r;
}
} // namespace

int main()
{
    // Butterworth filters: unity gain in the pass band, half power at the cutoff.
    {
        const Butterworth lp (2, Butterworth::Type::lowpass, 2500.0);
        check (near (lp.magnitudeAt (1.0), 1.0, 1e-6), "low-pass passes DC");
        check (near (lp.magnitudeAt (2500.0), halfPower, 1e-6), "low-pass is -3 dB at its cutoff");
        check (lp.magnitudeAt (23999.0) < 1e-3, "low-pass blocks Nyquist");

        const Butterworth hp (4, Butterworth::Type::highpass, 7200.0);
        check (hp.magnitudeAt (1.0) < 1e-9, "high-pass blocks DC");
        check (near (hp.magnitudeAt (7200.0), halfPower, 1e-6), "high-pass is -3 dB at its cutoff");
        check (near (hp.magnitudeAt (23999.0), 1.0, 1e-3), "high-pass passes Nyquist");

        const Butterworth hp1 (1, Butterworth::Type::highpass, 22.0);
        check (near (hp1.magnitudeAt (22.0), halfPower, 1e-6), "first-order high-pass is -3 dB at its cutoff");

        const Butterworth bp (2, Butterworth::Type::bandpass, 1500.0, 7500.0);
        check (near (bp.magnitudeAt (1500.0), halfPower, 1e-6), "band-pass is -3 dB at its low edge");
        check (near (bp.magnitudeAt (7500.0), halfPower, 1e-6), "band-pass is -3 dB at its high edge");
        check (bp.magnitudeAt (1.0) < 1e-6 && bp.magnitudeAt (23999.0) < 1e-3, "band-pass blocks DC and Nyquist");
    }

    // Random numbers: same seed, same sequence; mean and spread as expected.
    {
        Rng a (42), b (42), c (43);
        bool same = true, differs = false;
        for (int i = 0; i < 1000; ++i)
        {
            const double x = a.normal(), y = b.normal(), z = c.normal();
            same = same && x == y;
            differs = differs || x != z;
        }
        check (same, "same seed gives the same numbers");
        check (differs, "different seeds give different numbers");

        Rng r (7);
        double sum = 0.0, sumSq = 0.0;
        const int n = 200000;
        for (int i = 0; i < n; ++i) { const double v = r.normal(); sum += v; sumSq += v * v; }
        check (std::abs (sum / n) < 0.01 && std::abs (sumSq / n - 1.0) < 0.02, "normal numbers have mean 0 and spread 1");
    }

    // Every A3 sound: right length, peak at -1 dBFS, deterministic (T2), and round robins differ.
    {
        const double target = std::pow (10.0, -1.0 / 20.0);
        const Recipe recipes[] = { kickA3(), snareA3(), hatA3(), rimA3() };

        for (const auto& r : recipes)
        {
            const auto x = renderRecipe (r, 0);
            const auto again = renderRecipe (r, 0);
            const auto other = renderRecipe (r, 1);

            if (x.size() != samplesFor (r.number ("length_ms"))) std::printf ("  (%s)\n", r.id.c_str());
            check (x.size() == samplesFor (r.number ("length_ms")), "render has the recipe's length");
            check (near (peak (x), target, 1e-9), "render peaks at -1 dBFS");
            check (x == again, "same recipe and round robin give identical renders (T2)");
            check (x != other, "round robins differ");
        }
    }

    // Rough shape: the kick is dark and the closed hat bright; both die away.
    {
        const auto kick = measure (renderRecipe (kickA3(), 0));
        const auto hat = measure (renderRecipe (hatA3(), 0));
        check (kick.spectralCentroidHz < 1500.0, "kick is low");
        check (hat.spectralCentroidHz > 6000.0, "closed hat is high");
        check (kick.decayToMinus40DbMs > 100 && kick.decayToMinus40DbMs < 700, "kick decays within its length");
        check (hat.decayToMinus40DbMs < 200, "closed hat is short");
    }

    if (failures == 0)
        std::printf ("All Kit Factory tests passed.\n");

    return failures == 0 ? 0 : 1;
}
