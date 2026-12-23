#include "chanticleer/kitfactory/NumpyRandom.h"

#include <array>
#include <cmath>

namespace chanticleer::kitfactory
{

namespace
{
// 64 x 64 -> 128 bit multiply in plain C++ (MSVC has no 128-bit integer type).
void multiply (std::uint64_t a, std::uint64_t b, std::uint64_t& high, std::uint64_t& low)
{
    const std::uint64_t aLow = a & 0xffffffffu, aHigh = a >> 32, bLow = b & 0xffffffffu, bHigh = b >> 32;
    const std::uint64_t ll = aLow * bLow, lh = aLow * bHigh, hl = aHigh * bLow;
    const std::uint64_t middle = (ll >> 32) + (lh & 0xffffffffu) + (hl & 0xffffffffu);
    high = aHigh * bHigh + (lh >> 32) + (hl >> 32) + (middle >> 32);
    low = a * b;
}

void add128 (std::uint64_t& high, std::uint64_t& low, std::uint64_t otherHigh, std::uint64_t otherLow)
{
    low += otherLow;
    high += otherHigh + (low < otherLow ? 1u : 0u);
}

// The ziggurat: the bell curve cut into 256 layers of equal area.
constexpr double tailStart = 3.6541528853610087963519472518;

struct Ziggurat
{
    std::array<std::uint64_t, 256> inside {};
    std::array<double, 256> width {}, height {};

    Ziggurat()
    {
        const double steps = 4503599627370496.0; // 2^52
        // Every layer has the area of the bottom one: a rectangle plus the tail beyond it.
        const double layerArea = tailStart * std::exp (-0.5 * tailStart * tailStart)
                               + std::sqrt (std::acos (-1.0) / 2.0) * std::erfc (tailStart / std::sqrt (2.0));
        double edge = tailStart, previous = tailStart;
        const double base = layerArea / std::exp (-0.5 * edge * edge);
        inside[0] = static_cast<std::uint64_t> (edge / base * steps);
        inside[1] = 0;
        width[0] = base / steps;
        width[255] = edge / steps;
        height[0] = 1.0;
        height[255] = std::exp (-0.5 * edge * edge);
        for (std::size_t i = 254; i >= 1; --i)
        {
            edge = std::sqrt (-2.0 * std::log (layerArea / edge + std::exp (-0.5 * edge * edge)));
            inside[i + 1] = static_cast<std::uint64_t> (edge / previous * steps);
            previous = edge;
            height[i] = std::exp (-0.5 * edge * edge);
            width[i] = edge / steps;
        }
    }
};
} // namespace

NumpyRandom::NumpyRandom (std::uint32_t seed)
{
    // numpy's SeedSequence: stirs the seed into a pool of four words.
    std::uint32_t hash = 0x43b0d7e5u;
    auto stir = [&hash] (std::uint32_t value)
    {
        value ^= hash;
        hash *= 0x931e8875u;
        value *= hash;
        return value ^ (value >> 16);
    };

    std::array<std::uint32_t, 4> pool {};
    for (std::size_t i = 0; i < 4; ++i)
        pool[i] = stir (i == 0 ? seed : 0u);
    for (std::size_t from = 0; from < 4; ++from)
        for (std::size_t to = 0; to < 4; ++to)
            if (from != to)
            {
                const std::uint32_t mixed = 0xca01f9ddu * pool[to] - 0x4973f715u * stir (pool[from]);
                pool[to] = mixed ^ (mixed >> 16);
            }

    std::array<std::uint64_t, 4> words {};
    hash = 0x8b51f9ddu;
    for (std::size_t i = 0; i < 8; ++i)
    {
        std::uint32_t value = pool[i % 4] ^ hash;
        hash *= 0x58f38dedu;
        value *= hash;
        value ^= value >> 16;
        words[i / 2] |= static_cast<std::uint64_t> (value) << (i % 2 == 0 ? 0 : 32);
    }

    incHigh = (words[2] << 1) | (words[3] >> 63);
    incLow = (words[3] << 1) | 1u;
    step();
    add128 (stateHigh, stateLow, words[0], words[1]);
    step();
}

void NumpyRandom::step()
{
    constexpr std::uint64_t multiplierHigh = 2549297995355413924ULL, multiplierLow = 4865540595714422341ULL;
    std::uint64_t high = 0, low = 0;
    multiply (stateLow, multiplierLow, high, low);
    high += stateHigh * multiplierLow + stateLow * multiplierHigh;
    add128 (high, low, incHigh, incLow);
    stateHigh = high;
    stateLow = low;
}

std::uint64_t NumpyRandom::next64()
{
    step();
    const std::uint64_t x = stateHigh ^ stateLow;
    const unsigned turn = static_cast<unsigned> (stateHigh >> 58);
    return (x >> turn) | (x << ((64 - turn) & 63));
}

std::uint32_t NumpyRandom::next32()
{
    if (hasSpare32)
    {
        hasSpare32 = false;
        return spare32;
    }
    const std::uint64_t x = next64();
    hasSpare32 = true;
    spare32 = static_cast<std::uint32_t> (x >> 32);
    return static_cast<std::uint32_t> (x & 0xffffffffu);
}

double NumpyRandom::random()
{
    return static_cast<double> (next64() >> 11) * (1.0 / 9007199254740992.0);
}

double NumpyRandom::uniform (double low, double high)
{
    return low + (high - low) * random();
}

double NumpyRandom::normal()
{
    static const Ziggurat z;
    for (;;)
    {
        const std::uint64_t r = next64();
        const auto layer = static_cast<std::size_t> (r & 0xff);
        const bool negative = ((r >> 8) & 1) != 0;
        const std::uint64_t place = (r >> 9) & 0x000fffffffffffffULL;
        const double x = (negative ? -1.0 : 1.0) * static_cast<double> (place) * z.width[layer];
        if (place < z.inside[layer])
            return x;

        if (layer == 0)
        {
            for (;;) // the far tail
            {
                const double xx = -std::log1p (-random()) / tailStart;
                const double yy = -std::log1p (-random());
                if (yy + yy > xx * xx)
                    return ((place >> 8) & 1) != 0 ? -(tailStart + xx) : tailStart + xx;
            }
        }
        if ((z.height[layer - 1] - z.height[layer]) * random() + z.height[layer] < std::exp (-0.5 * x * x))
            return x;
    }
}

double NumpyRandom::normal (double mean, double sd)
{
    return mean + sd * normal();
}

std::uint32_t NumpyRandom::integer (std::uint32_t count)
{
    std::uint64_t product = static_cast<std::uint64_t> (next32()) * count;
    if (static_cast<std::uint32_t> (product) < count)
    {
        const std::uint32_t threshold = (0u - count) % count; // redraw the few values that would be unfair
        while (static_cast<std::uint32_t> (product) < threshold)
            product = static_cast<std::uint64_t> (next32()) * count;
    }
    return static_cast<std::uint32_t> (product >> 32);
}

std::vector<double> NumpyRandom::uniforms (std::size_t n, double low, double high)
{
    std::vector<double> x (n);
    for (auto& v : x)
        v = uniform (low, high);
    return x;
}

std::vector<double> NumpyRandom::normals (std::size_t n, double mean, double sd)
{
    std::vector<double> x (n);
    for (auto& v : x)
        v = normal (mean, sd);
    return x;
}

} // namespace chanticleer::kitfactory
