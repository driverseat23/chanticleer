#pragma once

// A safety limiter on the app's output, so a loud beat never goes past what a
// sound card takes (which it would clip, harshly). It does nothing while the
// sound stays under the ceiling. When a peak would go over, the level drops at
// once, holds for a moment, then comes back smoothly. Both channels move together
// so the stereo picture stays put. No look-ahead, so it adds no delay.
//
// Real-time safe: no memory, no locks; process() only does arithmetic.

#include <algorithm>
#include <atomic>
#include <cmath>

namespace chanticleer
{
class SafetyLimiter
{
public:
    static constexpr float ceiling = 0.944f; // -0.5 dBFS

    void prepare (double sampleRate) noexcept
    {
        holdLength = static_cast<int> (sampleRate * 0.005);                     // 5 ms
        releaseCoefficient = static_cast<float> (std::exp (-1.0 / (sampleRate * 0.12))); // 120 ms
        reset();
    }

    void reset() noexcept
    {
        gain = 1.0f;
        holdLeft = 0;
    }

    // `right` may be nullptr for mono.
    void process (float* left, float* right, int numSamples) noexcept
    {
        float lowest = 1.0f;
        for (int i = 0; i < numSamples; ++i)
        {
            const float peak = right != nullptr ? std::max (std::abs (left[i]), std::abs (right[i])) : std::abs (left[i]);
            const float needed = peak > ceiling ? ceiling / peak : 1.0f;

            if (needed <= gain)
            {
                gain = needed; // down at once: nothing gets past the ceiling
                holdLeft = holdLength;
            }
            else if (holdLeft > 0)
            {
                --holdLeft;
            }
            else
            {
                gain = needed + (gain - needed) * releaseCoefficient; // back up smoothly
            }

            left[i] *= gain;
            if (right != nullptr)
                right[i] *= gain;
            lowest = std::min (lowest, gain);
        }
        lowestGain.store (lowest, std::memory_order_relaxed);
    }

    // How far the last block was turned down (1 = not at all), for a display.
    float getLowestGain() const noexcept { return lowestGain.load (std::memory_order_relaxed); }

private:
    float gain = 1.0f;
    float releaseCoefficient = 0.9998f;
    int holdLength = 240, holdLeft = 0;
    std::atomic<float> lowestGain { 1.0f };
};
} // namespace chanticleer
