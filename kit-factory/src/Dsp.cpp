#include "chanticleer/kitfactory/Dsp.h"

#include <algorithm>
#include <cmath>
#include <complex>
#include <stdexcept>

namespace chanticleer::kitfactory
{

namespace
{
constexpr double pi = 3.14159265358979323846;
using Complex = std::complex<double>;

std::uint64_t splitMix (std::uint64_t& x)
{
    std::uint64_t z = (x += 0x9e3779b97f4a7c15ULL);
    z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ULL;
    z = (z ^ (z >> 27)) * 0x94d049bb133111ebULL;
    return z ^ (z >> 31);
}

std::uint64_t rotl (std::uint64_t x, int k) { return (x << k) | (x >> (64 - k)); }
} // namespace

//==============================================================================
Rng::Rng (std::uint64_t seed)
{
    for (auto& word : s)
        word = splitMix (seed);
}

std::uint64_t Rng::next()
{
    // xoshiro256**
    const std::uint64_t result = rotl (s[1] * 5, 7) * 9;
    const std::uint64_t t = s[1] << 17;
    s[2] ^= s[0];
    s[3] ^= s[1];
    s[1] ^= s[2];
    s[0] ^= s[3];
    s[2] ^= t;
    s[3] = rotl (s[3], 45);
    return result;
}

double Rng::uniform()
{
    return static_cast<double> (next() >> 11) * (1.0 / 9007199254740992.0);
}

double Rng::uniform (double low, double high)
{
    return low + (high - low) * uniform();
}

double Rng::normal()
{
    if (hasSpare)
    {
        hasSpare = false;
        return spare;
    }

    // Box-Muller
    double u1 = uniform();
    while (u1 <= 0.0)
        u1 = uniform();
    const double u2 = uniform();
    const double radius = std::sqrt (-2.0 * std::log (u1));
    spare = radius * std::sin (2.0 * pi * u2);
    hasSpare = true;
    return radius * std::cos (2.0 * pi * u2);
}

double Rng::normal (double mean, double sd)
{
    return mean + sd * normal();
}

//==============================================================================
// Same steps as scipy.signal.butter(..., fs=fs, output="sos"): analog prototype,
// frequency transform, bilinear transform, then pairs of poles into sections.
Butterworth::Butterworth (int order, Type type, double lowHz, double highHz, double fs)
{
    if (order < 1 || order > 8)
        throw std::invalid_argument ("Butterworth order must be 1 to 8");

    const double nyquist = fs / 2.0;
    auto warp = [&] (double hz)
    {
        if (hz <= 0.0 || hz >= nyquist)
            throw std::invalid_argument ("filter frequency must be between 0 and Nyquist");
        // scipy works with fs = 2 after normalising: warped = 4 tan(pi * Wn / 2), Wn = hz / nyquist.
        return 4.0 * std::tan (pi * (hz / nyquist) / 2.0);
    };

    // Analog low-pass prototype: poles on the left half of the unit circle.
    std::vector<Complex> poles;
    for (int m = -order + 1; m < order; m += 2)
        poles.push_back (-std::exp (Complex (0.0, pi * m / (2.0 * order))));

    std::vector<Complex> zeros;
    double gain = 1.0;

    if (type == Type::lowpass)
    {
        const double wo = warp (lowHz);
        for (auto& p : poles) p *= wo;
        gain = std::pow (wo, order);
    }
    else if (type == Type::highpass)
    {
        const double wo = warp (lowHz);
        Complex prod (1.0, 0.0);
        for (auto& p : poles) { prod *= -p; p = wo / p; }
        gain = std::real (Complex (1.0, 0.0) / prod);
        zeros.assign (static_cast<size_t> (order), Complex (0.0, 0.0));
    }
    else
    {
        const double w1 = warp (lowHz), w2 = warp (highHz);
        if (w2 <= w1)
            throw std::invalid_argument ("bandpass needs low < high");
        const double bw = w2 - w1, wo = std::sqrt (w1 * w2);
        std::vector<Complex> bp;
        for (const auto& p : poles)
        {
            const Complex pl = p * bw / 2.0;
            const Complex root = std::sqrt (pl * pl - wo * wo);
            bp.push_back (pl + root);
            bp.push_back (pl - root);
        }
        poles = bp;
        zeros.assign (static_cast<size_t> (order), Complex (0.0, 0.0));
        gain = std::pow (bw, order);
    }

    // Bilinear transform with fs = 2 (fs2 = 4).
    const double fs2 = 4.0;
    Complex num (1.0, 0.0), den (1.0, 0.0);
    std::vector<Complex> zz, pz;
    for (const auto& z : zeros) { num *= (fs2 - z); zz.push_back ((fs2 + z) / (fs2 - z)); }
    for (const auto& p : poles) { den *= (fs2 - p); pz.push_back ((fs2 + p) / (fs2 - p)); }
    while (zz.size() < pz.size())
        zz.push_back (Complex (-1.0, 0.0));
    gain *= std::real (num / den);

    // Order the zeros so that a bandpass gives each section one zero at +1 and one at -1.
    std::vector<double> zeroList;
    {
        std::vector<double> plus, minus;
        for (const auto& z : zz) (std::real (z) > 0.0 ? plus : minus).push_back (std::real (z));
        while (! plus.empty() || ! minus.empty())
        {
            if (! plus.empty()) { zeroList.push_back (plus.back()); plus.pop_back(); }
            if (! minus.empty()) { zeroList.push_back (minus.back()); minus.pop_back(); }
        }
    }

    // Pair complex-conjugate poles; a real pole makes a first-order section.
    std::vector<std::vector<Complex>> groups;
    std::vector<bool> used (pz.size(), false);
    for (size_t i = 0; i < pz.size(); ++i)
    {
        if (used[i]) continue;
        used[i] = true;
        if (std::abs (std::imag (pz[i])) < 1.0e-12)
        {
            groups.push_back ({ pz[i] });
            continue;
        }
        size_t best = i;
        double bestDist = 1.0e300;
        for (size_t j = i + 1; j < pz.size(); ++j)
        {
            if (used[j]) continue;
            const double d = std::abs (pz[j] - std::conj (pz[i]));
            if (d < bestDist) { bestDist = d; best = j; }
        }
        used[best] = true;
        groups.push_back ({ pz[i], pz[best] });
    }

    size_t zi = 0;
    for (size_t g = 0; g < groups.size(); ++g)
    {
        Section s {};
        const auto& gp = groups[g];
        if (gp.size() == 1)
        {
            const double z0 = zeroList[zi++];
            s.b0 = 1.0; s.b1 = -z0; s.b2 = 0.0;
            s.a1 = -std::real (gp[0]); s.a2 = 0.0;
        }
        else
        {
            const double z0 = zeroList[zi++], z1 = zeroList[zi++];
            s.b0 = 1.0; s.b1 = -(z0 + z1); s.b2 = z0 * z1;
            s.a1 = -std::real (gp[0] + gp[1]);
            s.a2 = std::real (gp[0] * gp[1]);
        }
        if (g == 0)
        {
            s.b0 *= gain; s.b1 *= gain; s.b2 *= gain;
        }
        sections.push_back (s);
    }
}

Signal Butterworth::process (const Signal& input) const
{
    Signal x = input;
    for (const auto& s : sections)
    {
        double z1 = 0.0, z2 = 0.0; // transposed direct form II
        for (auto& v : x)
        {
            const double in = v;
            const double out = s.b0 * in + z1;
            z1 = s.b1 * in - s.a1 * out + z2;
            z2 = s.b2 * in - s.a2 * out;
            v = out;
        }
    }
    return x;
}

double Butterworth::magnitudeAt (double hz, double fs) const
{
    const Complex z = std::exp (Complex (0.0, 2.0 * pi * hz / fs));
    const Complex zi = 1.0 / z, zi2 = zi * zi;
    Complex h (1.0, 0.0);
    for (const auto& s : sections)
        h *= (s.b0 + s.b1 * zi + s.b2 * zi2) / (1.0 + s.a1 * zi + s.a2 * zi2);
    return std::abs (h);
}

//==============================================================================
std::size_t samplesFor (double lengthMs)
{
    return static_cast<std::size_t> (sampleRate * lengthMs / 1000.0);
}

Signal exponentialEnvelope (std::size_t n, double decayMs)
{
    Signal e (n);
    const double tau = decayMs / 1000.0;
    for (std::size_t i = 0; i < n; ++i)
        e[i] = std::exp (-(static_cast<double> (i) / sampleRate) / tau);
    return e;
}

Signal softClip (const Signal& x, double drive)
{
    Signal y (x.size());
    const double norm = std::tanh (drive);
    for (std::size_t i = 0; i < x.size(); ++i)
        y[i] = std::tanh (drive * x[i]) / norm;
    return y;
}

Signal noise (std::size_t n, Rng& rng)
{
    Signal x (n);
    for (auto& v : x)
        v = rng.normal();
    return x;
}

Signal hiss (std::size_t n, Rng& rng)
{
    const double level = std::pow (10.0, -72.0 / 20.0);
    Signal x = noise (n, rng);
    scale (x, level);
    return x;
}

double peak (const Signal& x)
{
    double p = 0.0;
    for (double v : x)
        p = std::max (p, std::abs (v));
    return p;
}

void scale (Signal& x, double gain)
{
    for (auto& v : x)
        v *= gain;
}

void normalisePeak (Signal& x, double targetPeak)
{
    const double p = peak (x);
    if (p > 0.0)
        scale (x, targetPeak / p);
}

void fadeOutEnd (Signal& x, double fadeSeconds)
{
    const auto fade = static_cast<std::size_t> (fadeSeconds * sampleRate);
    if (fade < 2 || fade > x.size())
        return;
    const std::size_t start = x.size() - fade;
    for (std::size_t i = 0; i < fade; ++i)
        x[start + i] *= 1.0 - static_cast<double> (i) / static_cast<double> (fade - 1); // numpy linspace(1, 0, fade)
}

void add (Signal& into, const Signal& other, double gain)
{
    const auto n = std::min (into.size(), other.size());
    for (std::size_t i = 0; i < n; ++i)
        into[i] += gain * other[i];
}

void fft (std::vector<Complex>& a)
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
        const Complex w = std::polar (1.0, -2.0 * pi / static_cast<double> (len));
        for (std::size_t i = 0; i < n; i += len)
        {
            Complex wn (1.0, 0.0);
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

Signal convolve (const Signal& x, const Signal& response)
{
    std::size_t size = 1;
    while (size < x.size() + response.size()) size <<= 1;

    // Both real signals share one transform, one in each half of the complex numbers.
    std::vector<Complex> z (size, Complex (0.0, 0.0));
    for (std::size_t i = 0; i < x.size(); ++i) z[i] = Complex (x[i], 0.0);
    for (std::size_t i = 0; i < response.size(); ++i) z[i] += Complex (0.0, response[i]);
    fft (z);

    // Product of the two spectra, conjugated so that a forward transform inverts it.
    std::vector<Complex> product (size);
    for (std::size_t k = 0; k < size; ++k)
    {
        const Complex a = z[k], b = std::conj (z[(size - k) % size]);
        product[k] = std::conj ((a * a - b * b) * Complex (0.0, -0.25));
    }
    fft (product);

    Signal y (x.size());
    for (std::size_t i = 0; i < y.size(); ++i)
        y[i] = product[i].real() / static_cast<double> (size);
    return y;
}

} // namespace chanticleer::kitfactory
