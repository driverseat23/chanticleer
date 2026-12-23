#pragma once

// The same random numbers as Python's numpy.random.default_rng (seed).
//
// Kits whose character comes from random draws (which tones a cymbal rings in,
// for example) were approved by ear from the Python prototypes. Drawing exactly
// the same numbers here makes the C++ renders the same sounds, not just similar
// ones. Written from the published algorithms: PCG64 (XSL-RR), numpy's
// SeedSequence, and the 256-layer ziggurat for normal numbers.

#include <cstdint>
#include <vector>

namespace chanticleer::kitfactory
{

class NumpyRandom
{
public:
    explicit NumpyRandom (std::uint32_t seed);

    double random();                                // [0, 1)
    double uniform (double low, double high);
    double normal();                                // mean 0, standard deviation 1
    double normal (double mean, double sd);
    std::uint32_t integer (std::uint32_t count);    // 0 to count - 1

    std::vector<double> uniforms (std::size_t n, double low, double high);
    std::vector<double> normals (std::size_t n, double mean = 0.0, double sd = 1.0);

private:
    std::uint64_t next64();
    std::uint32_t next32();
    void step();

    std::uint64_t stateHigh = 0, stateLow = 0, incHigh = 0, incLow = 0;
    bool hasSpare32 = false;
    std::uint32_t spare32 = 0;
};

} // namespace chanticleer::kitfactory
