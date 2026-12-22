#include "chanticleer/PlayEffects.h"

#include <algorithm>
#include <cmath>

namespace chanticleer
{

// The reverb is the classic Schroeder-Moorer design as tuned in Freeverb (public
// domain, Jezar at Dreampoint): eight damped comb filters and four all-passes per
// side, with the right side's delays a little longer for width.
namespace
{
constexpr std::array<int, 8> combTunings { 1116, 1188, 1277, 1356, 1422, 1491, 1557, 1617 };
constexpr std::array<int, 4> allpassTunings { 556, 441, 341, 225 };
constexpr int stereoSpread = 23;
constexpr double tuningRate = 44100.0;
} // namespace

float PlayEffects::Comb::process (float input, float feedback, float damp) noexcept
{
    const float output = buffer[index];
    store = output * (1.0f - damp) + store * damp;
    buffer[index] = input + store * feedback;
    if (++index >= buffer.size())
        index = 0;
    return output;
}

float PlayEffects::Allpass::process (float input) noexcept
{
    const float delayed = buffer[index];
    buffer[index] = input + delayed * 0.5f;
    if (++index >= buffer.size())
        index = 0;
    return delayed - input;
}

void PlayEffects::prepare (double sampleRate, int)
{
    const double scale = (sampleRate > 0.0 ? sampleRate : 48000.0) / tuningRate;
    for (size_t side = 0; side < 2; ++side)
    {
        const int spread = side == 0 ? 0 : stereoSpread;
        for (size_t i = 0; i < numCombs; ++i)
            combs[side][i].buffer.assign (static_cast<size_t> (std::max (1.0, std::round ((combTunings[i] + spread) * scale))), 0.0f);
        for (size_t i = 0; i < numAllpasses; ++i)
            allpasses[side][i].buffer.assign (static_cast<size_t> (std::max (1.0, std::round ((allpassTunings[i] + spread) * scale))), 0.0f);
    }

    // About 20 ms to follow the finger.
    smoothing = static_cast<float> (1.0 - std::exp (-1.0 / (0.02 * (sampleRate > 0.0 ? sampleRate : 48000.0))));
    reset();
}

void PlayEffects::reset() noexcept
{
    for (auto& side : combs)
        for (auto& c : side)
        {
            std::fill (c.buffer.begin(), c.buffer.end(), 0.0f);
            c.index = 0;
            c.store = 0.0f;
        }
    for (auto& side : allpasses)
        for (auto& a : side)
        {
            std::fill (a.buffer.begin(), a.buffer.end(), 0.0f);
            a.index = 0;
        }
    space = spaceTarget.load();
    grit = gritTarget.load();
    heldSample = holdCounter = tapeTone = 0.0f;
}

void PlayEffects::setSpace (float amount) noexcept { spaceTarget.store (std::clamp (amount, 0.0f, 1.0f)); }
void PlayEffects::setGrit (float amount) noexcept { gritTarget.store (std::clamp (amount, 0.0f, 1.0f)); }

float PlayEffects::gritSample (float x, float amount) noexcept
{
    // Lower sample rate: hold each sample for up to 6 samples (about 8 kHz at 48 kHz).
    const float hold = 1.0f + 5.0f * amount;
    holdCounter += 1.0f;
    if (holdCounter >= hold)
    {
        holdCounter -= hold;
        heldSample = x;
    }
    float y = heldSample;

    // Fewer bits: from 16 down to 5 at full grit.
    const float bits = 16.0f - 11.0f * amount;
    const float levels = std::exp2 (bits - 1.0f);
    y = std::round (y * levels) / levels;

    // Tape: drive into a soft curve, then a gentle loss of top end.
    const float drive = 1.0f + 5.0f * amount;
    y = std::tanh (y * drive) / std::tanh (drive);
    const float toneCoeff = 0.15f + 0.6f * (1.0f - amount);
    tapeTone += (y - tapeTone) * toneCoeff;
    y = tapeTone;

    // Blend, so small moves of the finger give a little grit.
    return x + (y - x) * std::min (1.0f, amount * 3.0f);
}

void PlayEffects::process (const float* in, float* left, float* right, int numSamples) noexcept
{
    const float spaceGoal = spaceTarget.load (std::memory_order_relaxed);
    const float gritGoal = gritTarget.load (std::memory_order_relaxed);

    for (int i = 0; i < numSamples; ++i)
    {
        space += (spaceGoal - space) * smoothing;
        grit += (gritGoal - grit) * smoothing;

        float dry = in[i];
        if (grit > 1.0e-4f)
            dry = gritSample (dry, grit);
        else
            tapeTone = heldSample = dry; // stays ready for a smooth start

        // The reverb is fed by `space` and always rings out, so letting go never cuts the tail.
        const float roomSize = 0.70f + 0.18f * space;
        const float feedback = roomSize;
        const float damp = 0.35f;
        const float send = dry * space * 0.03f; // Freeverb's fixed input gain

        float wet[2] = { 0.0f, 0.0f };
        for (size_t side = 0; side < 2; ++side)
        {
            float acc = 0.0f;
            for (auto& c : combs[side])
                acc += c.process (send, feedback, damp);
            for (auto& a : allpasses[side])
                acc = a.process (acc);
            wet[side] = acc;
        }

        const float wetGain = 3.0f;
        left[i] = dry + wet[0] * wetGain;
        right[i] = dry + wet[1] * wetGain;
    }
}

} // namespace chanticleer
