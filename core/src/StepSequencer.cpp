#include "chanticleer/StepSequencer.h"

#include <algorithm>
#include <cmath>

namespace chanticleer
{

//==============================================================================
Step StepPattern::get (int pad, int step) const noexcept
{
    if (pad < 0 || pad >= numPads || step < 0 || step >= maxSteps)
        return {};
    const auto raw = cells[static_cast<size_t> (pad)][static_cast<size_t> (step)].load (std::memory_order_relaxed);
    return { static_cast<float> (raw & 0x7f) / 127.0f, (raw & 0x80) != 0 };
}

void StepPattern::set (int pad, int step, Step value) noexcept
{
    if (pad < 0 || pad >= numPads || step < 0 || step >= maxSteps)
        return;
    std::uint8_t raw = 0;
    if (value.velocity > 0.0f)
    {
        const auto v = std::clamp (static_cast<int> (std::lround (value.velocity * 127.0f)), 1, 127);
        raw = static_cast<std::uint8_t> (v | (value.accent ? 0x80 : 0));
    }
    cells[static_cast<size_t> (pad)][static_cast<size_t> (step)].store (raw, std::memory_order_relaxed);
}

void StepPattern::clear() noexcept
{
    for (auto& row : cells)
        for (auto& c : row)
            c.store (0, std::memory_order_relaxed);
}

void StepPattern::setLength (int steps) noexcept
{
    length.store (std::clamp (steps, 1, maxSteps), std::memory_order_relaxed);
}

PatternData StepPattern::getData() const noexcept
{
    PatternData data;
    static_assert (sizeof (data.cells) == static_cast<size_t> (numPads * maxSteps));
    for (size_t pad = 0; pad < cells.size(); ++pad)
        for (size_t s = 0; s < cells[pad].size(); ++s)
            data.cells[pad][s] = cells[pad][s].load (std::memory_order_relaxed);
    data.length = getLength();
    return data;
}

void StepPattern::setData (const PatternData& data) noexcept
{
    for (size_t pad = 0; pad < cells.size(); ++pad)
        for (size_t s = 0; s < cells[pad].size(); ++s)
            cells[pad][s].store (data.cells[pad][s], std::memory_order_relaxed);
    setLength (data.length);
}

//==============================================================================
void StepSequencer::prepare (double newSampleRate) noexcept
{
    sampleRate = newSampleRate > 0.0 ? newSampleRate : 48000.0;
    reset();
}

void StepSequencer::setTempo (double bpm) noexcept { tempo = std::clamp (bpm, 40.0, 240.0); }
void StepSequencer::setSwing (double amount) noexcept { swing = std::clamp (amount, 0.5, 0.75); }

void StepSequencer::reset() noexcept
{
    sampleCount = 0;
    anchorSample = 0;
    anchorStep = 0.0;
    anchorTempo = tempo;
    nextStep = 0;
    currentStep = 0;
    sectionStart = 0;
    fillActive = false;
}

float StepSequencer::accentedVelocity (Step s) noexcept
{
    return s.accent ? std::min (1.0f, s.velocity * 1.26f) : s.velocity;
}

double StepSequencer::stepTime (std::int64_t step) const noexcept
{
    // Swing delays every second sixteenth: at 0.5 it is straight, at 0.75 the
    // off-beat sits three quarters of the way through the pair (S3).
    const double delay = (step % 2 == 1) ? (swing - 0.5) * 2.0 : 0.0;
    return static_cast<double> (step) + delay;
}

int StepSequencer::process (const StepPattern& pattern, int numSamples,
                            Event* events, Beat* beats, int& numBeats, int maxBeats) noexcept
{
    return run (&pattern, nullptr, numSamples, events, beats, numBeats, maxBeats);
}

int StepSequencer::process (const PatternBank& bank, int numSamples,
                            Event* events, Beat* beats, int& numBeats, int maxBeats) noexcept
{
    return run (nullptr, &bank, numSamples, events, beats, numBeats, maxBeats);
}

int StepSequencer::run (const StepPattern* single, const PatternBank* bank, int numSamples,
                        Event* events, Beat* beats, int& numBeats, int maxBeats) noexcept
{
    numBeats = 0;
    if (numSamples <= 0)
        return 0;

    // Hits are placed from a fixed anchor (the last Play or tempo change), in whole
    // samples, so rounding never builds up however long it plays.
    if (tempo != anchorTempo)
    {
        anchorStep += static_cast<double> (sampleCount - anchorSample) * anchorTempo / (sampleRate * 60.0 / stepsPerBeat);
        anchorSample = sampleCount;
        anchorTempo = tempo;
    }

    const double samplesPerStep = getSamplesPerStep();
    const std::int64_t blockEnd = sampleCount + numSamples;
    constexpr int stepsPerBar = stepsPerBeat * 4;
    int count = 0;

    for (;;)
    {
        const double at = static_cast<double> (anchorSample) + (stepTime (nextStep) - anchorStep) * samplesPerStep;
        const auto eventSample = static_cast<std::int64_t> (std::floor (at + 0.5));
        if (eventSample >= blockEnd)
            break;

        const int offset = static_cast<int> (std::max<std::int64_t> (0, eventSample - sampleCount));
        const bool barLine = nextStep % stepsPerBar == 0;

        const StepPattern* pattern = single;
        if (bank != nullptr)
        {
            // A tap on Fill that started and ended between two steps still plays the fill.
            const bool fillHeld = bank->fillHeld.load (std::memory_order_relaxed);
            const bool fillTapped = bank->fillTapped.exchange (false, std::memory_order_relaxed);
            if (barLine)
            {
                const int queued = std::clamp (bank->queuedSection.load (std::memory_order_relaxed), 0, PatternBank::numSections - 1);
                if (queued != playingSection || nextStep == 0)
                {
                    playingSection = queued;
                    sectionStart = nextStep;
                }
                if (! fillHeld)
                    fillActive = false;
            }
            if (fillHeld || fillTapped)
                fillActive = true;

            pattern = &bank->patterns[static_cast<size_t> (fillActive ? PatternBank::fill : playingSection)];
        }

        const int stepInPattern = static_cast<int> ((nextStep - sectionStart) % pattern->getLength());

        if (nextStep % stepsPerBeat == 0 && numBeats < maxBeats)
            beats[numBeats++] = { offset, barLine };

        for (int pad = 0; pad < StepPattern::numPads && count < maxEventsPerBlock; ++pad)
        {
            const auto s = pattern->get (pad, stepInPattern);
            if (s.isOn())
                events[count++] = { offset, pad, accentedVelocity (s) };
        }

        currentStep = stepInPattern;
        ++nextStep;
    }

    sampleCount = blockEnd;
    return count;
}

} // namespace chanticleer
