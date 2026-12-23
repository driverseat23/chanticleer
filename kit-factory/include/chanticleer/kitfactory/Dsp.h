#pragma once

// Building blocks for rendering factory sounds at build time (Kit Factory).
// These mirror the scipy and numpy calls the Python reference renderer uses
// (prototypes/), so the C++ renders measure the same (test T3).
// Not for the real-time audio thread: these allocate freely.

#include <complex>
#include <cstdint>
#include <vector>

namespace chanticleer::kitfactory
{

constexpr double sampleRate = 48000.0;

using Signal = std::vector<double>;

// Deterministic random numbers: the same seed gives the same sound (test T2).
class Rng
{
public:
    explicit Rng (std::uint64_t seed);

    double uniform();                       // [0, 1)
    double uniform (double low, double high);
    double normal();                        // mean 0, standard deviation 1
    double normal (double mean, double sd);

private:
    std::uint64_t next();
    std::uint64_t s[4];
    bool hasSpare = false;
    double spare = 0.0;
};

// Butterworth filter as a cascade of second-order sections, designed like
// scipy.signal.butter (bilinear transform with pre-warping).
class Butterworth
{
public:
    enum class Type { lowpass, highpass, bandpass };

    // For bandpass, give both edges: lowHz and highHz. Otherwise highHz is ignored.
    Butterworth (int order, Type type, double lowHz, double highHz = 0.0, double fs = sampleRate);

    Signal process (const Signal& input) const;

    // Gain (linear) at a frequency, for tests.
    double magnitudeAt (double hz, double fs = sampleRate) const;

private:
    struct Section { double b0, b1, b2, a1, a2; };
    std::vector<Section> sections;
};

Signal exponentialEnvelope (std::size_t n, double decayMs);
Signal softClip (const Signal& x, double drive);       // tanh(drive x) / tanh(drive)
Signal noise (std::size_t n, Rng& rng);                 // standard normal
Signal hiss (std::size_t n, Rng& rng);                  // analog noise floor at -72 dB
double peak (const Signal& x);
void scale (Signal& x, double gain);
void normalisePeak (Signal& x, double targetPeak = 1.0);
void fadeOutEnd (Signal& x, double fadeSeconds = 0.005);
void add (Signal& into, const Signal& other, double gain = 1.0);
void fft (std::vector<std::complex<double>>& a);        // in place; the length must be a power of two
Signal convolve (const Signal& x, const Signal& response); // reverb: as long as x, the rest is cut
std::size_t samplesFor (double lengthMs);               // int(SR * ms / 1000), as in Python

} // namespace chanticleer::kitfactory
