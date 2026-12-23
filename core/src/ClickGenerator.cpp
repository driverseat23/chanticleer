#include "chanticleer/ClickGenerator.h"

#include <algorithm>
#include <cmath>

namespace chanticleer
{

namespace
{
    constexpr double twoPi = 6.283185307179586;
    constexpr double clickLengthSeconds = 0.030;
    constexpr double accentPitchHz = 1500.0;
    constexpr double normalPitchHz = 1000.0;
    constexpr float accentGain = 0.5f;
    constexpr float normalGain = 0.35f;
}

void ClickGenerator::prepare (double newSampleRate) noexcept
{
    sampleRate = newSampleRate > 0.0 ? newSampleRate : 48000.0;
    clickLengthSamples = std::max (1, static_cast<int> (std::lround (clickLengthSeconds * sampleRate)));

    // Fade to about -60 dB over the click's length.
    envelopeDecay = std::exp (std::log (0.001) / clickLengthSamples);

    updateBeatLength();
    reset();
}

void ClickGenerator::setTempo (double beatsPerMinute) noexcept
{
    tempo = std::clamp (beatsPerMinute, 20.0, 400.0);
    updateBeatLength();
}

void ClickGenerator::setBeatsPerBar (int beats) noexcept
{
    beatsPerBar = std::clamp (beats, 1, 32);
    beatInBar %= beatsPerBar;
}

void ClickGenerator::setClicksPerBeat (int clicks) noexcept
{
    clicksPerBeat = std::clamp (clicks, 1, 4);
    updateBeatLength();
}

void ClickGenerator::reset() noexcept
{
    samplesUntilNextBeat = 0.0;
    beatInBar = 0;
    clickSamplesLeft = 0;
}

void ClickGenerator::updateBeatLength() noexcept
{
    samplesPerBeat = sampleRate * 60.0 / (tempo * clicksPerBeat);
}

void ClickGenerator::startClick (bool accented) noexcept
{
    clickSamplesLeft = clickLengthSamples;
    phase = 0.0;
    phaseIncrement = twoPi * (accented ? accentPitchHz : normalPitchHz) / sampleRate;
    envelope = 1.0;
    clickGain = accented ? accentGain : normalGain;
}

void ClickGenerator::process (float* output, int numSamples) noexcept
{
    for (int i = 0; i < numSamples; ++i)
    {
        if (samplesUntilNextBeat <= 0.0)
        {
            startClick (beatInBar == 0);
            beatInBar = (beatInBar + 1) % beatsPerBar;
            samplesUntilNextBeat += samplesPerBeat;
        }

        samplesUntilNextBeat -= 1.0;

        if (clickSamplesLeft > 0)
        {
            output[i] += clickGain * static_cast<float> (envelope * std::sin (phase));
            phase += phaseIncrement;
            envelope *= envelopeDecay;
            --clickSamplesLeft;
        }
    }
}

void ClickGenerator::render (float* output, int numSamples) noexcept
{
    for (int i = 0; i < numSamples && clickSamplesLeft > 0; ++i)
    {
        output[i] += clickGain * static_cast<float> (envelope * std::sin (phase));
        phase += phaseIncrement;
        envelope *= envelopeDecay;
        --clickSamplesLeft;
    }
}

} // namespace chanticleer
