#include "chanticleer/kitfactory/AcousticModels.h"

#include "chanticleer/kitfactory/NumpyRandom.h"

#include <algorithm>
#include <cmath>
#include <complex>
#include <stdexcept>

namespace chanticleer::kitfactory
{

namespace
{
constexpr double pi = 3.14159265358979323846;
const double dbToLog = std::log (10.0) / 20.0;
using Type = Butterworth::Type;

double seconds (std::size_t i) { return static_cast<double> (i) / sampleRate; }

double fromDb (double db) { return std::exp (db * dbToLog); }

double clamp01 (double x) { return std::clamp (x, 0.0, 1.0); }

// Straight lines between the points (xs rising), flat beyond both ends, like numpy.interp.
double interpolate (double x, const std::vector<double>& xs, const std::vector<double>& ys)
{
    if (x <= xs.front()) return ys.front();
    if (x >= xs.back()) return ys.back();
    const auto i = static_cast<std::size_t> (std::upper_bound (xs.begin(), xs.end(), x) - xs.begin());
    return ys[i - 1] + (ys[i] - ys[i - 1]) * (x - xs[i - 1]) / (xs[i] - xs[i - 1]);
}

const std::vector<double>& listOfSize (const Recipe& r, const char* name, std::size_t size)
{
    const auto& values = r.list (name);
    if (size == 0 || values.size() != size)
        throw std::invalid_argument (r.id + ": wrong number of values in " + name);
    return values;
}

std::size_t countOf (const Recipe& r, const char* name)
{
    const double v = r.number (name);
    if (v < 2.0 || v > 100000.0)
        throw std::invalid_argument (r.id + ": bad count " + name);
    return static_cast<std::size_t> (v);
}

double standardDeviation (const Signal& x, std::size_t n)
{
    n = std::min (n, x.size());
    double mean = 0.0, sum = 0.0;
    for (std::size_t i = 0; i < n; ++i) mean += x[i];
    mean /= static_cast<double> (n);
    for (std::size_t i = 0; i < n; ++i) sum += (x[i] - mean) * (x[i] - mean);
    return std::sqrt (sum / static_cast<double> (n));
}

Signal bandNoise (std::size_t n, double lowHz, double highHz, NumpyRandom& rng)
{
    return Butterworth (2, Type::bandpass, lowHz, highHz).process (rng.normals (n));
}

// A very short filtered burst of noise: a stick touching metal or skin. Peak 1.
Signal stickClick (std::size_t n, double decayMs, double lowHz, double highHz, NumpyRandom& rng)
{
    Signal x = rng.normals (n);
    const auto env = exponentialEnvelope (n, decayMs);
    for (std::size_t i = 0; i < n; ++i)
        x[i] *= env[i];
    x = Butterworth (2, Type::bandpass, lowHz, highHz).process (x);
    normalisePeak (x);
    return x;
}

// One ringing tone of a cymbal or tube, fading by fadeDbPerSecond, added into out from `start`.
void addTone (Signal& out, double hz, double phase, double gain, double fadeDbPerSecond, std::size_t start = 0)
{
    const auto turn = std::polar (std::exp (-fadeDbPerSecond * dbToLog / sampleRate), 2.0 * pi * hz / sampleRate);
    const double tr = turn.real(), ti = turn.imag();
    double re = gain * std::cos (phase), im = gain * std::sin (phase);
    for (std::size_t i = start; i < out.size(); ++i)
    {
        out[i] += im;
        const double next = re * tr - im * ti;
        im = re * ti + im * tr;
        re = next;
    }
}

//==============================================================================
// A drum head hit with a stick. The blow stretches the skin, so the note starts
// sharp and sinks to pitch; a few strong tones carry the note while dozens of
// small ones give the slap of the skin and die almost at once.
Signal drumHead (const Recipe& r, std::size_t n, double tune, double decay, NumpyRandom& rng)
{
    NumpyRandom skin (static_cast<std::uint32_t> (r.number ("head_seed"))); // the same drum on every hit
    const auto& ratios = r.list ("ratios");
    const auto& gains = listOfSize (r, "gains_db", ratios.size());
    const auto& skinFade = listOfSize (r, "skin_fade_db_s", 2);
    const auto& stickHz = listOfSize (r, "stick_hz", 2);
    const double f0 = r.number ("f0_hz") * tune;

    // Phase of a 1 Hz tone that starts sharp by `glide` and settles.
    Signal turns (n);
    double sum = 0.0;
    for (std::size_t i = 0; i < n; ++i)
    {
        sum += 1.0 + r.number ("glide") * std::exp (-seconds (i) * 1000.0 / r.number ("glide_ms"));
        turns[i] = 2.0 * pi * sum / sampleRate;
    }

    Signal out (n, 0.0);
    for (std::size_t k = 0; k < ratios.size(); ++k)
    {
        const double rate = r.number ("fade_db_s") / decay
                          * (k == 0 ? 1.0 : r.number ("overtone_fade") * (1.0 + 0.25 * static_cast<double> (k)));
        const double phase = k == 0 ? 0.0 : rng.uniform (0.0, 1.2);
        for (std::size_t i = 0; i < n; ++i)
        {
            // Real heads drop quickly at first, then hang on.
            const double ring = 0.72 * fromDb (gains[k] - 1.35 * rate * seconds (i))
                              + 0.28 * fromDb (gains[k] - 0.6 * rate * seconds (i));
            out[i] += ring * std::sin (f0 * ratios[k] * turns[i] + phase);
        }
    }

    const auto count = countOf (r, "skin_modes");
    const auto freqs = skin.uniforms (count, f0 * 2.8, r.number ("skin_top_hz"));
    const auto rateSpread = skin.uniforms (count, 0.7, 1.3);
    const auto levelSpread = skin.normals (count, 0.0, 3.0);
    const auto hitSpread = rng.normals (count, 0.0, 1.5);
    const auto [lowest, highest] = std::minmax_element (freqs.begin(), freqs.end());
    const std::size_t slapLength = std::min (n, static_cast<std::size_t> (0.8 * sampleRate));
    for (std::size_t k = 0; k < count; ++k)
    {
        const double span = (freqs[k] - *lowest) / (*highest - *lowest);
        const double rate = (skinFade[0] + (skinFade[1] - skinFade[0]) * span) * rateSpread[k] / decay;
        const double db = r.number ("skin_db") - 9.0 * span + levelSpread[k] + hitSpread[k];
        const double phase = rng.uniform (0.0, 6.28);
        for (std::size_t i = 0; i < slapLength; ++i)
            out[i] += 0.5 * fromDb (db - rate * seconds (i)) * std::sin (freqs[k] * turns[i] + phase);
    }

    const Signal stick = stickClick (n, r.number ("stick_ms"), stickHz[0], stickHz[1], rng);
    const double stickLevel = r.number ("stick_level");
    for (std::size_t i = 0; i < n; ++i)
        out[i] = out[i] * std::min (1.0, seconds (i) / 0.0007) + stickLevel * stick[i];
    return out;
}

// The drum above, plus steel wires that are thrown off the bottom head and slap
// back: they start a moment late, stay loud, then settle.
Signal wiredSnare (const Recipe& r, std::size_t n, double tune, double decay, NumpyRandom& rng)
{
    const auto& wireHz = listOfSize (r, "wire_hz", 2);
    Signal out = drumHead (r, n, tune, decay, rng);
    normalisePeak (out);

    Signal rattle = Butterworth (2, Type::lowpass, 420.0).process (rng.normals (n));
    double mean = 0.0;
    for (auto& v : rattle) { v = std::abs (v); mean += v; }
    mean /= static_cast<double> (n);

    Signal wires = bandNoise (n, wireHz[0], wireHz[1], rng);
    for (std::size_t i = 0; i < n; ++i)
        wires[i] *= 0.5 + 0.5 * rattle[i] / mean;

    const double hold = r.number ("wire_hold_ms"), settle = r.number ("wire_ms") * decay;
    const double level = r.number ("wire_level") * 0.33 / standardDeviation (wires, n);
    for (std::size_t i = 0; i < n; ++i)
    {
        const double ms = seconds (i) * 1000.0;
        const double amp = clamp01 ((ms - 1.0) / 3.0)
                         * (ms < hold ? 1.0 - 0.35 * ms / hold : 0.65 * std::exp (-(ms - hold) / settle));
        out[i] += level * amp * wires[i];
    }
    return out;
}

// The tones of one piece of bronze: evenly spread in frequency, some much louder
// than others. The stick never lands on the same spot, so each hit balances them anew.
struct Bronze
{
    std::vector<double> hz, levelDb, fade;

    Bronze (const Recipe& r, double decay, bool sorted, NumpyRandom& rng)
    {
        NumpyRandom metal (static_cast<std::uint32_t> (r.number ("metal_seed"))); // the same cymbal on every hit
        const auto count = countOf (r, "modes");
        const auto& tiltHz = r.list ("tilt_hz");
        const auto& tiltDb = listOfSize (r, "tilt_db", tiltHz.size());
        const auto& fadeAt = listOfSize (r, "fade_db_s", tiltHz.size());

        hz = metal.uniforms (count, r.number ("lo_hz"), r.number ("hi_hz"));
        if (sorted)
            std::sort (hz.begin(), hz.end());
        levelDb = metal.normals (count, 0.0, r.number ("spread_db"));
        for (std::size_t k = 0; k < count; ++k)
            levelDb[k] += interpolate (hz[k], tiltHz, tiltDb) + rng.normal (0.0, 1.5);
        fade = metal.uniforms (count, 0.65, 1.4);
        for (std::size_t k = 0; k < count; ++k)
            fade[k] *= interpolate (hz[k], tiltHz, fadeAt) / decay;
    }
};

// Hats and ride: the treble dies first, and the stick adds a very short tick.
Signal bronzeCymbal (const Recipe& r, std::size_t n, double tune, double decay, NumpyRandom& rng)
{
    const Bronze metal (r, decay, true, rng);
    Signal out (n, 0.0);
    double power = 0.0;
    for (std::size_t k = 0; k < metal.hz.size(); ++k)
    {
        addTone (out, metal.hz[k] * tune, rng.uniform (0.0, 2.0 * pi), fromDb (metal.levelDb[k]), metal.fade[k]);
        power += fromDb (2.0 * metal.levelDb[k]);
    }
    scale (out, 1.0 / std::sqrt (power));

    const Signal splash = bandNoise (n, 3000.0, 14000.0, rng);
    const Signal wash = bandNoise (n, 2500.0, 10000.0, rng);
    const Signal tick = stickClick (n, 1.6, 1800.0, 9000.0, rng);
    const auto splashEnv = exponentialEnvelope (n, r.number ("splash_ms"));
    const auto washEnv = exponentialEnvelope (n, r.number ("wash_ms") * decay);
    for (std::size_t i = 0; i < n; ++i)
        out[i] += r.number ("splash_level") * splash[i] * splashEnv[i] + r.number ("wash_level") * wash[i] * washEnv[i];

    scale (out, 1.0 / standardDeviation (out, static_cast<std::size_t> (0.05 * sampleRate)));
    add (out, tick, r.number ("tick_level"));
    for (std::size_t i = 0; i < n; ++i)
        out[i] *= std::min (1.0, seconds (i) / 0.0004);
    return out;
}

// A big cymbal hit on the edge: the low clang speaks first and the shimmer blooms
// a few hundredths of a second later, as the bronze starts to boil.
Signal bronzeCrash (const Recipe& r, std::size_t n, double tune, double decay, NumpyRandom& rng)
{
    const Bronze metal (r, decay, false, rng);
    const auto& tiltHz = r.list ("tilt_hz");
    const auto& bloomMs = listOfSize (r, "bloom_ms", tiltHz.size());

    Signal out (n, 0.0);
    for (std::size_t k = 0; k < metal.hz.size(); ++k)
    {
        const double phase = rng.uniform (0.0, 6.28), gain = fromDb (metal.levelDb[k]);
        const double bloom = interpolate (metal.hz[k], tiltHz, bloomMs) / 1000.0;
        // gain * fade * (1 - 0.85 exp (-t / bloom)), as two fading tones
        addTone (out, metal.hz[k] * tune, phase, gain, metal.fade[k]);
        addTone (out, metal.hz[k] * tune, phase, -0.85 * gain, metal.fade[k] + 1.0 / (bloom * dbToLog));
    }
    scale (out, 1.0 / standardDeviation (out, static_cast<std::size_t> (0.15 * sampleRate)));

    const Signal wash = bandNoise (n, 2500.0, 13000.0, rng);
    const auto washEnv = exponentialEnvelope (n, r.number ("wash_ms") * decay);
    const double washLevel = r.number ("wash_level") / standardDeviation (wash, n);
    const Signal strike = stickClick (n, 4.0, 700.0, 7000.0, rng);
    const double strikeLevel = 4.0 * r.number ("strike_level");
    for (std::size_t i = 0; i < n; ++i)
    {
        const double t = seconds (i);
        out[i] += washLevel * wash[i] * (1.0 - std::exp (-t / 0.03)) * washEnv[i] + strikeLevel * strike[i];
        out[i] *= std::min (1.0, t / 0.0006);
    }
    return out;
}

// Small metal tubes knocking together in the wind: random tubes, random gaps,
// each a pair of almost equal tones so that it shimmers.
Signal windChimes (const Recipe& r, std::size_t n, double tune, double decay, NumpyRandom& rng)
{
    NumpyRandom metal (static_cast<std::uint32_t> (r.number ("metal_seed")));
    const auto bars = countOf (r, "bars");
    const double lowest = std::log (r.number ("lo_hz")), highest = std::log (r.number ("hi_hz"));
    auto tubes = metal.uniforms (bars, 0.985, 1.015);
    for (std::size_t k = 0; k < bars; ++k)
        tubes[k] *= std::exp (lowest + (highest - lowest) * static_cast<double> (k) / static_cast<double> (bars - 1)) * tune;
    const auto split = metal.uniforms (bars, 0.6, 2.4);

    // A gust: knocks crowd together early, then thin out.
    auto times = rng.uniforms (countOf (r, "strikes"), 0.0, 1.0);
    for (auto& t : times)
        t = r.number ("spread_ms") * std::pow (t, 1.5) / 1000.0;
    std::sort (times.begin(), times.end());

    Signal out (n, 0.0);
    for (const double when : times)
    {
        const auto k = static_cast<std::size_t> (rng.integer (static_cast<std::uint32_t> (bars)));
        const auto start = static_cast<std::size_t> (when * sampleRate);
        const double f = tubes[k], hit = rng.uniform (0.25, 1.0);
        const double rate = r.number ("fade_db_s") / decay * (0.7 + 0.6 * f / 4000.0);
        if (start >= n)
            continue;

        Signal knock (n - start, 0.0);
        addTone (knock, f, 0.0, hit, rate);
        addTone (knock, f + split[k], 1.0, 0.7 * hit, rate);
        for (std::size_t i = 0; i < std::min<std::size_t> (knock.size(), 24); ++i)
            knock[i] *= std::min (1.0, seconds (i) / 0.0005);
        for (std::size_t i = 0; i < knock.size(); ++i)
            out[start + i] += knock[i];
        if (2.76 * f < 15000.0)
            addTone (out, 2.76 * f, 0.0, hit * fromDb (r.number ("overtone_db") + 5.0), 3.0 * rate, start);
    }
    return out;
}

//==============================================================================
void normaliseEnergy (Signal& x)
{
    double sum = 0.0;
    for (double v : x) sum += v * v;
    scale (x, 1.0 / std::sqrt (sum));
}

// A dense burst of reverb that is cut off sharply.
Signal gateResponse (double gateMs)
{
    NumpyRandom rng (9001); // the same room for every drum
    Signal room = bandNoise (samplesFor (gateMs + 60.0), 160.0, 6500.0, rng);
    for (std::size_t i = 0; i < room.size(); ++i)
    {
        const double ms = seconds (i) * 1000.0;
        room[i] *= clamp01 ((ms - 6.0) / 14.0) * fromDb (-9.0 * ms / gateMs)
                 * std::pow (clamp01 ((gateMs + 45.0 - ms) / 45.0), 1.5);
    }
    normaliseEnergy (room);
    return room;
}

// A long hall. The treble is swallowed by air and stone sooner than the rest.
Signal hallResponse (double hallSeconds)
{
    struct Band { double low, high, gain, share; };
    NumpyRandom rng (9002);
    const auto n = static_cast<std::size_t> (sampleRate * hallSeconds * 1.1);
    Signal hall (n, 0.0);
    for (const auto& b : { Band { 130.0, 500.0, 0.9, 1.0 }, Band { 500.0, 2000.0, 1.0, 0.9 }, Band { 2000.0, 6500.0, 0.55, 0.5 } })
    {
        const Signal band = bandNoise (n, b.low, b.high, rng);
        const double gain = b.gain / standardDeviation (band, n);
        for (std::size_t i = 0; i < n; ++i)
            hall[i] += gain * band[i] * std::pow (10.0, -3.0 * seconds (i) / (hallSeconds * b.share));
    }
    for (std::size_t i = 0; i < n; ++i)
        hall[i] *= clamp01 ((seconds (i) - 0.028) / 0.05);
    normaliseEnergy (hall);
    return hall;
}

Signal gatedHall (Signal x, const Stage& s)
{
    const std::size_t n = x.size();
    normalisePeak (x);

    if (const double crush = s.number ("crush"); crush > 0.0)
    {
        // Parallel compression: a flattened copy underneath brings up the body and the room.
        const double keep = std::exp (-1.0 / (0.012 * sampleRate));
        Signal flat (n);
        double level = 0.0;
        for (std::size_t i = 0; i < n; ++i)
        {
            level = (1.0 - keep) * x[i] * x[i] + keep * level;
            flat[i] = x[i] / (std::sqrt (level) + 0.06);
        }
        normalisePeak (flat);
        add (x, flat, crush * 0.35);
    }

    // Both reverbs in one go: their responses are simply added together first.
    Signal space = hallResponse (s.number ("hall_s"));
    scale (space, s.number ("hall_mix"));
    if (const double gateMix = s.number ("gate_mix"); gateMix > 0.0)
    {
        const Signal gate = gateResponse (s.number ("gate_ms"));
        space.resize (std::max (space.size(), gate.size()), 0.0);
        add (space, gate, gateMix);
    }
    add (x, convolve (x, space));
    normalisePeak (x);

    x = softClip (x, s.number ("drive"));
    x = Butterworth (2, Type::highpass, 32.0).process (x);
    x = Butterworth (2, Type::lowpass, s.number ("lp_hz")).process (x);

    const auto end = static_cast<std::size_t> (0.25 * static_cast<double> (n)); // let the last of the hall sink away smoothly
    for (std::size_t i = 0; i < end; ++i)
        x[n - end + i] *= std::pow (1.0 - static_cast<double> (i) / static_cast<double> (end - 1), 1.5);
    return x;
}
} // namespace

//==============================================================================
bool isAcousticModel (const std::string& m)
{
    return m == "drum_head" || m == "wired_snare" || m == "bronze_cymbal" || m == "bronze_crash" || m == "wind_chimes";
}

bool isAcousticStage (const std::string& stage)
{
    return stage == "gated_hall";
}

Signal renderAcoustic (const Recipe& r, int roundRobin)
{
    NumpyRandom rng (static_cast<std::uint32_t> (r.seed + 1000ULL * static_cast<std::uint64_t> (roundRobin)));
    double tune = 1.0, decay = 1.0;
    if (roundRobin > 0 && r.drift)
    {
        tune += rng.normal (0.0, r.drift->tunePct / 100.0);
        decay += rng.normal (0.0, r.drift->decayPct / 100.0);
    }

    const auto n = samplesFor (r.number ("length_ms"));
    if (n < static_cast<std::size_t> (0.2 * sampleRate))
        throw std::invalid_argument (r.id + ": length_ms is too short for this model");

    Signal x;
    if (r.model == "drum_head")          x = drumHead (r, n, tune, decay, rng);
    else if (r.model == "wired_snare")   x = wiredSnare (r, n, tune, decay, rng);
    else if (r.model == "bronze_cymbal") x = bronzeCymbal (r, n, tune, decay, rng);
    else if (r.model == "bronze_crash")  x = bronzeCrash (r, n, tune, decay, rng);
    else if (r.model == "wind_chimes")   x = windChimes (r, n, tune, decay, rng);
    else throw std::invalid_argument (r.id + ": unknown model " + r.model);

    for (const auto& stage : r.chain)
    {
        if (stage.name != "gated_hall")
            throw std::invalid_argument (r.id + ": unknown stage " + stage.name);
        x = gatedHall (std::move (x), stage);
    }

    fadeOutEnd (x, 0.01);
    normalisePeak (x, std::pow (10.0, -1.0 / 20.0));
    return x;
}

} // namespace chanticleer::kitfactory
