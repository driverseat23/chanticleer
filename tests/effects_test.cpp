// Tests for the Play mode effects pad (L4): dry when untouched, a stereo reverb
// tail that rings out after the finger lifts, and grit that changes the sound
// without blowing up the level.

#include "chanticleer/PlayEffects.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <vector>

using namespace chanticleer;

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

constexpr double rate = 48000.0;
constexpr int block = 480;

struct Out
{
    std::vector<float> left, right;
};

// Runs `input` through the effects in blocks and returns both sides.
Out run (PlayEffects& fx, const std::vector<float>& input)
{
    Out out { std::vector<float> (input.size()), std::vector<float> (input.size()) };
    for (size_t at = 0; at < input.size(); at += block)
    {
        const int n = static_cast<int> (std::min<size_t> (block, input.size() - at));
        fx.process (input.data() + at, out.left.data() + at, out.right.data() + at, n);
    }
    return out;
}

float peak (const std::vector<float>& v, size_t from, size_t to)
{
    float p = 0.0f;
    for (size_t i = from; i < std::min (to, v.size()); ++i)
        p = std::max (p, std::abs (v[i]));
    return p;
}

std::vector<float> impulse (size_t length)
{
    std::vector<float> v (length, 0.0f);
    v[0] = 1.0f;
    return v;
}
} // namespace

int main()
{
    // Untouched, the pad changes nothing.
    {
        PlayEffects fx;
        fx.prepare (rate, block);
        std::vector<float> in (48000);
        for (size_t i = 0; i < in.size(); ++i)
            in[i] = 0.5f * static_cast<float> (std::sin (0.05 * static_cast<double> (i)));
        const auto out = run (fx, in);
        bool same = true;
        for (size_t i = 0; i < in.size(); ++i)
            same = same && out.left[i] == in[i] && out.right[i] == in[i];
        check (same, "with the pad untouched the sound is exactly dry");
    }

    // Space: a hit gets a stereo tail, which keeps ringing after the finger lifts.
    {
        PlayEffects fx;
        fx.setSpace (1.0f);
        fx.prepare (rate, block); // starts at full space
        const auto out = run (fx, impulse (48000 * 4));
        check (peak (out.left, 24000, 48000) > 0.001f && peak (out.right, 24000, 48000) > 0.001f,
               "full space gives an audible tail half a second later");
        bool differs = false;
        for (size_t i = 24000; i < 48000 && ! differs; ++i)
            differs = std::abs (out.left[i] - out.right[i]) > 1.0e-4f;
        check (differs, "the tail is wide: left and right differ");
        check (peak (out.left, 48000 * 3, 48000 * 4) < peak (out.left, 24000, 48000) * 0.1f, "the tail dies away");

        // Lift the finger just after a hit: the tail must not be cut off.
        PlayEffects lifted;
        lifted.setSpace (1.0f);
        lifted.prepare (rate, block);
        auto in = impulse (4800);
        auto first = run (lifted, in);
        lifted.setSpace (0.0f);
        auto after = run (lifted, std::vector<float> (24000, 0.0f));
        check (peak (after.left, 2400, 24000) > 0.0005f, "lifting the finger lets the tail ring out");
    }

    // Grit: changes the sound, stays within level, and lifting returns to dry.
    {
        PlayEffects fx;
        fx.setGrit (1.0f);
        fx.prepare (rate, block);
        std::vector<float> in (48000);
        for (size_t i = 0; i < in.size(); ++i)
            in[i] = 0.8f * static_cast<float> (std::sin (2.0 * 3.14159265358979 * 220.0 * static_cast<double> (i) / rate));
        const auto out = run (fx, in);
        double difference = 0.0;
        bool finite = true;
        for (size_t i = 0; i < in.size(); ++i)
        {
            difference += std::abs (out.left[i] - in[i]);
            finite = finite && std::isfinite (out.left[i]);
        }
        check (difference / static_cast<double> (in.size()) > 0.02, "full grit changes the sound");
        check (finite && peak (out.left, 0, in.size()) <= 1.05f, "full grit keeps the level in check");

        fx.setGrit (0.0f);
        run (fx, std::vector<float> (4800, 0.0f)); // 100 ms for the smoothing to settle
        const auto dry = run (fx, in);
        double left = 0.0;
        for (size_t i = 0; i < in.size(); ++i)
            left += std::abs (dry.left[i] - in[i]);
        check (left / static_cast<double> (in.size()) < 1.0e-4, "after lifting, grit is gone");
    }

    if (failures == 0)
        std::printf ("All effects tests passed.\n");
    return failures == 0 ? 0 : 1;
}
