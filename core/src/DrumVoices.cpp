#include "chanticleer/DrumVoices.h"

#include <algorithm>
#include <cmath>

namespace chanticleer
{

int DrumKit::findPad (const std::string& padName) const
{
    for (size_t i = 0; i < pads.size(); ++i)
        if (pads[i].name == padName)
            return static_cast<int> (i);
    return -1;
}

void DrumVoices::setKit (const DrumKit* newKit, double hostSampleRate) noexcept
{
    stopAll();
    for (auto& v : voices)
        v = Voice {};

    kit = newKit;
    const double rate = hostSampleRate > 0.0 ? hostSampleRate : 48000.0;
    step = kit != nullptr ? kit->sampleRate / rate : 1.0;
    chokeFadeSamples = std::max (1, static_cast<int> (rate * 0.005)); // 5 ms

    nextVariation.assign (kit != nullptr ? kit->pads.size() : 0, 0);
}

float DrumVoices::velocityToGain (float velocity) noexcept
{
    const float v = std::clamp (velocity, 0.0f, 1.0f);
    return v * v; // about -12 dB at half velocity
}

void DrumVoices::stopAll() noexcept
{
    for (auto& v : voices)
        v.sample = nullptr;
}

void DrumVoices::trigger (int pad, float velocity) noexcept
{
    if (kit == nullptr || pad < 0 || pad >= static_cast<int> (kit->pads.size())
        || pad >= static_cast<int> (nextVariation.size()))
        return;

    const auto& p = kit->pads[static_cast<size_t> (pad)];
    if (p.variations.empty())
        return;

    // Choke: fade out anything playing in the same group (including this pad).
    if (p.chokeGroup >= 0)
        for (auto& v : voices)
            if (v.sample != nullptr && v.chokeGroup == p.chokeGroup && v.fadeLeft == 0)
                v.fadeLeft = chokeFadeSamples;

    // A free voice, else the one that started longest ago.
    Voice* target = nullptr;
    for (auto& v : voices)
        if (v.sample == nullptr) { target = &v; break; }
    if (target == nullptr)
    {
        target = &voices[0];
        for (auto& v : voices)
            if (v.startOrder < target->startOrder)
                target = &v;
    }

    auto& next = nextVariation[static_cast<size_t> (pad)];
    const auto& sample = p.variations[static_cast<size_t> (next)];
    next = (next + 1) % static_cast<int> (p.variations.size());

    target->sample = &sample;
    target->position = 0.0;
    target->gain = p.gain * velocityToGain (velocity);
    target->pad = pad;
    target->chokeGroup = p.chokeGroup;
    target->fadeLeft = 0;
    target->startOrder = ++hitCounter;
}

void DrumVoices::process (float* output, int numSamples) noexcept
{
    for (auto& v : voices)
    {
        if (v.sample == nullptr)
            continue;

        const auto& s = *v.sample;
        const double length = static_cast<double> (s.size());

        for (int i = 0; i < numSamples; ++i)
        {
            if (v.position >= length - 1.0)
            {
                v.sample = nullptr;
                break;
            }

            // Linear interpolation covers a host running at another sample rate.
            const auto index = static_cast<size_t> (v.position);
            const float frac = static_cast<float> (v.position - static_cast<double> (index));
            float value = s[index] + frac * (s[index + 1] - s[index]);

            float gain = v.gain;
            if (v.fadeLeft > 0)
            {
                gain *= static_cast<float> (v.fadeLeft) / static_cast<float> (chokeFadeSamples);
                if (--v.fadeLeft == 0)
                {
                    output[i] += value * gain;
                    v.sample = nullptr;
                    break;
                }
            }

            output[i] += value * gain;
            v.position += step;
        }
    }
}

int DrumVoices::getActiveVoiceCount() const noexcept
{
    int n = 0;
    for (const auto& v : voices)
        if (v.sample != nullptr)
            ++n;
    return n;
}

} // namespace chanticleer
