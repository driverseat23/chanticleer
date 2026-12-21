#include "chanticleer/kitfactory/Models.h"

#include <algorithm>
#include <cmath>
#include <complex>
#include <stdexcept>

namespace chanticleer::kitfactory
{

double Recipe::number (const std::string& name) const
{
    const auto it = numbers.find (name);
    if (it == numbers.end())
        throw std::invalid_argument (id + ": missing parameter " + name);
    return it->second;
}

const std::vector<double>& Recipe::list (const std::string& name) const
{
    const auto it = lists.find (name);
    if (it == lists.end())
        throw std::invalid_argument (id + ": missing list parameter " + name);
    return it->second;
}

namespace
{
constexpr double pi = 3.14159265358979323846;
const double minusOneDb = std::pow (10.0, -1.0 / 20.0);

// Reference: render_recipes.finish_simple()
Signal finishSimple (Signal x, Rng& rng)
{
    add (x, hiss (x.size(), rng));
    fadeOutEnd (x);
    normalisePeak (x, minusOneDb);
    return x;
}

//==============================================================================
// Version 1 analog models (prototypes/kit_a3_analog_box.py)

Signal analogSnare (const Recipe& r, Rng& rng)
{
    const auto n = samplesFor (r.number ("length_ms"));
    const auto& toneHz = r.list ("tone_hz");

    Signal tone (n, 0.0);
    for (double f : toneHz)
        for (std::size_t i = 0; i < n; ++i)
            tone[i] += std::sin (2.0 * pi * f * (static_cast<double> (i) / sampleRate));

    const auto toneEnv = exponentialEnvelope (n, r.number ("tone_decay_ms"));
    const double toneLevel = r.number ("tone_level") / static_cast<double> (toneHz.size());
    for (std::size_t i = 0; i < n; ++i)
        tone[i] *= toneEnv[i] * toneLevel;

    const Butterworth band (2, Butterworth::Type::bandpass, r.number ("noise_hp_hz"), r.number ("noise_lp_hz"));
    Signal noiseBand = band.process (noise (n, rng));
    const auto noiseEnv = exponentialEnvelope (n, r.number ("noise_decay_ms"));
    const double noiseLevel = r.number ("noise_level");
    for (std::size_t i = 0; i < n; ++i)
        tone[i] += noiseBand[i] * noiseEnv[i] * noiseLevel;

    return softClip (tone, r.number ("drive"));
}

double square (double phase)
{
    // scipy.signal.square with duty 0.5: +1 for the first half of each cycle.
    const double wrapped = std::fmod (phase, 2.0 * pi);
    return (wrapped < 0.0 ? wrapped + 2.0 * pi : wrapped) < pi ? 1.0 : -1.0;
}

Signal analogHat (const Recipe& r, Rng& rng)
{
    const auto n = samplesFor (r.number ("length_ms"));
    const Signal white = noise (n, rng);

    // Six detuned square waves give the metallic edge of analog hats.
    const double freqs[] = { 205.3, 304.4, 369.6, 522.7, 540.0, 800.0 };
    Signal metal (n, 0.0);
    for (double f : freqs)
    {
        const double offset = rng.uniform (0.0, 6.28);
        for (std::size_t i = 0; i < n; ++i)
            metal[i] += square (2.0 * pi * f * (static_cast<double> (i) / sampleRate) + offset) / 6.0;
    }

    const double mix = r.number ("metal_mix");
    Signal source (n);
    for (std::size_t i = 0; i < n; ++i)
        source[i] = (1.0 - mix) * white[i] + mix * metal[i];

    const Butterworth highpass (4, Butterworth::Type::highpass, r.number ("hp_hz"));
    Signal out = highpass.process (source);
    const auto env = exponentialEnvelope (n, r.number ("decay_ms"));
    const double attackSamples = 0.0005 * sampleRate;
    for (std::size_t i = 0; i < n; ++i)
        out[i] *= env[i] * std::min (1.0, static_cast<double> (i) / attackSamples);
    return out;
}

//==============================================================================
// Version 2 circuit-style models (prototypes/kit_a3_v2.py)

struct DriftFactors { double tune = 1.0, decay = 1.0, pulse = 1.0; };

Signal triggerPulse (std::size_t n, double widthMs, double smoothHz)
{
    Signal p (n, 0.0);
    const auto width = std::max<std::size_t> (1, static_cast<std::size_t> (widthMs / 1000.0 * sampleRate));
    for (std::size_t i = 0; i < std::min (width, n); ++i)
        p[i] = 1.0;
    return Butterworth (1, Butterworth::Type::lowpass, smoothHz).process (p);
}

// TPT state-variable band-pass whose cutoff rises with its own output level.
Signal resonator (const Signal& excitation, double baseHz, double decayMs,
                  double pitchDepth = 0.0, double sensitivity = 0.0, double envReleaseMs = 15.0)
{
    Signal y (excitation.size());
    double ic1 = 0.0, ic2 = 0.0, env = 0.0;
    const double release = std::exp (-1.0 / (envReleaseMs / 1000.0 * sampleRate));

    for (std::size_t i = 0; i < excitation.size(); ++i)
    {
        const double f = baseHz * (1.0 + pitchDepth * std::tanh (sensitivity * env));
        const double g = std::tan (pi * f / sampleRate);
        const double k = 1.0 / (pi * f * decayMs / 1000.0);
        const double a1 = 1.0 / (1.0 + g * (g + k));
        const double a2 = g * a1;
        const double a3 = g * a2;
        const double v3 = excitation[i] - ic2;
        const double v1 = a1 * ic1 + a2 * v3;
        const double v2 = ic2 + a2 * ic1 + a3 * v3;
        ic1 = 2.0 * v1 - ic1;
        ic2 = 2.0 * v2 - ic2;
        const double out = k * v1; // unity-gain band-pass
        y[i] = out;
        env = std::max (std::abs (out), env * release);
    }
    return y;
}

Signal analogOut (Signal x, double drive, double bias, double lpHz, Rng& rng, double hpHz = 22.0)
{
    normalisePeak (x);
    const double offset = std::tanh (drive * bias);
    for (auto& v : x)
        v = std::tanh (drive * (v + bias)) - offset;

    x = Butterworth (1, Butterworth::Type::highpass, hpHz).process (x);
    x = Butterworth (1, Butterworth::Type::lowpass, lpHz).process (x);
    normalisePeak (x);
    add (x, hiss (x.size(), rng));
    fadeOutEnd (x);
    normalisePeak (x, minusOneDb);
    return x;
}

Signal pingedKick (const Recipe& r, const DriftFactors& d, Rng& rng)
{
    const auto n = samplesFor (r.number ("length_ms"));
    const Signal pulse = triggerPulse (n, r.number ("pulse_ms") * d.pulse, 3000.0);
    const double f0 = r.number ("base_hz") * d.tune;
    const double decay = r.number ("decay_ms") * d.decay;

    const double calibration = peak (resonator (pulse, f0, decay));
    Signal body = resonator (pulse, f0, decay, r.number ("pitch_depth"), 2.0 / calibration);
    normalisePeak (body);

    Signal tick = Butterworth (1, Butterworth::Type::highpass, 100.0).process (pulse);
    normalisePeak (tick);
    add (body, tick, r.number ("tick_mix"));

    return analogOut (body, r.number ("drive"), r.number ("bias"), r.number ("lp_hz"), rng);
}

Signal pingedRim (const Recipe& r, const DriftFactors& d, Rng& rng)
{
    const auto n = samplesFor (r.number ("length_ms"));
    const Signal pulse = triggerPulse (n, r.number ("pulse_ms") * d.pulse, 8000.0);

    const auto& freqs = r.list ("res_hz");
    const auto& decays = r.list ("res_decay_ms");
    const auto& mixes = r.list ("res_mix");
    if (freqs.size() != decays.size() || freqs.size() != mixes.size())
        throw std::invalid_argument (r.id + ": res_hz, res_decay_ms and res_mix need the same length");

    Signal out (n, 0.0);
    for (std::size_t j = 0; j < freqs.size(); ++j)
    {
        Signal res = resonator (pulse, freqs[j] * d.tune, decays[j] * d.decay);
        normalisePeak (res);
        add (out, res, mixes[j]);
    }

    out = Butterworth (2, Butterworth::Type::highpass, r.number ("hp_hz")).process (out);
    normalisePeak (out);

    const double drive = r.number ("drive"), bias = r.number ("bias");
    const double offset = std::tanh (drive * bias);
    for (auto& v : out)
        v = std::tanh (drive * (v + bias)) - offset;
    normalisePeak (out);

    Signal stick = Butterworth (2, Butterworth::Type::bandpass, 2500.0, 7000.0).process (noise (n, rng));
    for (std::size_t i = 0; i < n; ++i)
        stick[i] *= std::exp (-(static_cast<double> (i) / sampleRate) / 0.004);
    normalisePeak (stick);

    const double gateS = r.number ("gate_ms") / 1000.0;
    const double stickLevel = r.number ("stick_noise");
    for (std::size_t i = 0; i < n; ++i)
    {
        const double t = static_cast<double> (i) / sampleRate;
        const double gate = std::exp (-t / gateS) * std::min (1.0, t / 0.001);
        out[i] = out[i] * gate + stickLevel * stick[i];
    }

    return analogOut (out, 1.2, 0.05, r.number ("lp_hz"), rng);
}

//==============================================================================
void fft (std::vector<std::complex<double>>& a)
{
    const std::size_t n = a.size();
    for (std::size_t i = 1, j = 0; i < n; ++i)
    {
        std::size_t bit = n >> 1;
        for (; j & bit; bit >>= 1) j ^= bit;
        j ^= bit;
        if (i < j) std::swap (a[i], a[j]);
    }
    for (std::size_t len = 2; len <= n; len <<= 1)
    {
        const std::complex<double> w = std::polar (1.0, -2.0 * pi / static_cast<double> (len));
        for (std::size_t i = 0; i < n; i += len)
        {
            std::complex<double> wn (1.0, 0.0);
            for (std::size_t k = 0; k < len / 2; ++k)
            {
                const auto u = a[i + k], v = a[i + k + len / 2] * wn;
                a[i + k] = u + v;
                a[i + k + len / 2] = u - v;
                wn *= w;
            }
        }
    }
}
} // namespace

//==============================================================================
bool isSupportedModel (const std::string& model)
{
    return model == "analog_snare" || model == "analog_hat"
        || model == "pinged_resonator_kick" || model == "pinged_resonator_rim";
}

Signal renderRecipe (const Recipe& recipe, int roundRobin)
{
    if (roundRobin < 0)
        throw std::invalid_argument ("round robin must be 0 or more");

    Rng rng (recipe.seed + 1000ULL * static_cast<std::uint64_t> (roundRobin));
    const auto& m = recipe.model;

    if (m == "analog_snare") return finishSimple (analogSnare (recipe, rng), rng);
    if (m == "analog_hat")   return finishSimple (analogHat (recipe, rng), rng);

    if (m == "pinged_resonator_kick" || m == "pinged_resonator_rim")
    {
        DriftFactors d;
        if (roundRobin > 0 && recipe.drift)
        {
            d.tune = 1.0 + rng.normal (0.0, recipe.drift->tunePct / 100.0);
            d.decay = 1.0 + rng.normal (0.0, recipe.drift->decayPct / 100.0);
            d.pulse = 1.0 + rng.normal (0.0, recipe.drift->pulsePct / 100.0);
        }
        return m == "pinged_resonator_kick" ? pingedKick (recipe, d, rng) : pingedRim (recipe, d, rng);
    }

    throw std::invalid_argument (recipe.id + ": unknown model " + m);
}

Metrics measure (const Signal& x)
{
    Metrics result;
    if (x.empty())
        return result;

    result.peakDbfs = 20.0 * std::log10 (peak (x));
    result.lengthMs = static_cast<int> (static_cast<double> (x.size()) / sampleRate * 1000.0);

    // RMS in 5 ms frames, relative to the loudest frame.
    const auto win = static_cast<std::size_t> (0.005 * sampleRate);
    const std::size_t frames = x.size() / win;
    std::vector<double> rms (frames, 0.0);
    double maxRms = 0.0;
    for (std::size_t f = 0; f < frames; ++f)
    {
        double sum = 0.0;
        for (std::size_t i = 0; i < win; ++i)
            sum += x[f * win + i] * x[f * win + i];
        rms[f] = std::sqrt (sum / static_cast<double> (win));
        maxRms = std::max (maxRms, rms[f]);
    }

    int lastAbove = -1;
    std::vector<double> rmsDb (frames);
    for (std::size_t f = 0; f < frames; ++f)
    {
        rmsDb[f] = 20.0 * std::log10 (rms[f] / maxRms + 1.0e-12);
        if (rmsDb[f] > -40.0)
            lastAbove = static_cast<int> (f);
    }
    result.decayToMinus40DbMs = lastAbove >= 0 ? (lastAbove + 1) * 5 : 0;
    result.levelAtEndDb = frames >= 2 ? rmsDb[frames - 2] : 0.0;

    // Spectral centroid of the magnitude spectrum (zero-padded to a power of two).
    std::size_t size = 1;
    while (size < x.size()) size <<= 1;
    std::vector<std::complex<double>> spectrum (size, 0.0);
    for (std::size_t i = 0; i < x.size(); ++i)
        spectrum[i] = x[i];
    fft (spectrum);
    double weighted = 0.0, total = 0.0;
    for (std::size_t k = 0; k <= size / 2; ++k)
    {
        const double mag = std::abs (spectrum[k]);
        weighted += mag * static_cast<double> (k) * sampleRate / static_cast<double> (size);
        total += mag;
    }
    result.spectralCentroidHz = total > 0.0 ? weighted / total : 0.0;
    return result;
}

} // namespace chanticleer::kitfactory
