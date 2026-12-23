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
    if ((raw & 0x7f) == 0)
        return {};
    return { static_cast<float> (raw & 0x7f) / 127.0f, (raw & 0x80) != 0,
             static_cast<float> (static_cast<int> (raw >> 8) - 500) / 1000.0f };
}

void StepPattern::set (int pad, int step, Step value) noexcept
{
    if (pad < 0 || pad >= numPads || step < 0 || step >= maxSteps)
        return;
    std::uint32_t raw = 0;
    if (value.velocity > 0.0f)
    {
        const auto v = std::clamp (static_cast<int> (std::lround (value.velocity * 127.0f)), 1, 127);
        const auto n = std::clamp (static_cast<int> (std::lround (value.nudge * 1000.0f)), -500, 500);
        raw = static_cast<std::uint32_t> (v | (value.accent ? 0x80 : 0) | ((n + 500) << 8));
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
    static_assert (sizeof (data.cells) == sizeof (std::uint32_t) * static_cast<size_t> (numPads * maxSteps));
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
void StepSequencer::setMetre (int index) noexcept { metre = metres[static_cast<size_t> (std::clamp (index, 0, static_cast<int> (metres.size()) - 1))]; }

void StepSequencer::reset (int countInSteps) noexcept
{
    sampleCount = 0;
    anchorSample = 0;
    anchorStep = -static_cast<double> (countInSteps);
    anchorTempo = tempo;
    nextStep = -countInSteps;
    currentStep = 0;
    sectionStart = 0;
    fillActive = false;
    playedEarly = 0;
    numLateHits = 0;
    played.fill ({});
}

void StepSequencer::setRecording (PatternBank* target, bool replace) noexcept
{
    if (target != nullptr && recordTarget == nullptr)
        wiped.fill (0);
    recordTarget = target;
    replacing = replace;
}

void StepSequencer::setQuantize (double strength) noexcept { quantize = std::clamp (strength, 0.0, 1.0); }

int StepSequencer::getCountInBeat() const noexcept
{
    // nextStep is the step after the one sounding: -15 to -12 is the first click in 4/4.
    const int click = metre.stepsPerClick;
    return nextStep > 0 ? 0 : static_cast<int> (std::min<std::int64_t> (metre.stepsPerBar / click, (click - nextStep) / click));
}

float StepSequencer::accentedVelocity (Step s) noexcept
{
    return s.accent ? std::min (1.0f, s.velocity * 1.26f) : s.velocity;
}

double StepSequencer::stepTime (std::int64_t step) const noexcept
{
    // Swing delays every second sixteenth: at 0.5 it is straight, at 0.75 the
    // off-beat sits three quarters of the way through the pair (S3).
    const double delay = (step & 1) != 0 ? (swing - 0.5) * 2.0 : 0.0;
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

std::int64_t StepSequencer::sampleAt (double time) const noexcept
{
    // Hits are placed from a fixed anchor (the last Play or tempo change), in whole
    // samples, so rounding never builds up however long it plays.
    const double at = static_cast<double> (anchorSample) + (time - anchorStep) * getSamplesPerStep();
    return static_cast<std::int64_t> (std::floor (at + 0.5));
}

StepSequencer::Choice StepSequencer::choose (const StepPattern* single, const PatternBank* bank, bool fillTapped) const noexcept
{
    Choice c { single, 0, 0, playingPart, sectionStart, fillActive };
    if (bank != nullptr)
    {
        const bool fillHeld = bank->fillHeld.load (std::memory_order_relaxed);
        if ((nextStep - sectionStart) % metre.stepsPerBar == 0) // the bar line
        {
            const int queued = std::clamp (bank->queuedPart.load (std::memory_order_relaxed), 0, PatternBank::numParts - 1);
            if (queued != c.part || nextStep == 0)
            {
                c.part = queued;
                c.sectionStart = nextStep;
            }
            if (! fillHeld)
                c.fill = false;
        }
        // A tap on Fill that started and ended between two steps still plays the fill.
        if (fillHeld || fillTapped)
            c.fill = true;

        c.index = c.fill ? PatternBank::fill : c.part;
        c.pattern = &bank->patterns[static_cast<size_t> (c.index)];
    }
    c.stepInPattern = static_cast<int> ((nextStep - c.sectionStart) % c.pattern->getLength());
    return c;
}

bool StepSequencer::willBeWiped (const Choice& c) const noexcept
{
    return recordTarget != nullptr && replacing
        && (wiped[static_cast<size_t> (c.index)] & (std::uint64_t { 1 } << c.stepInPattern)) == 0;
}

void StepSequencer::wipe (const Choice& c) noexcept
{
    for (int pad = 0; pad < StepPattern::numPads; ++pad)
        recordTarget->patterns[static_cast<size_t> (c.index)].set (pad, c.stepInPattern, {});
    wiped[static_cast<size_t> (c.index)] |= std::uint64_t { 1 } << c.stepInPattern;
}

int StepSequencer::run (const StepPattern* single, const PatternBank* bank, int numSamples,
                        Event* events, Beat* beats, int& numBeats, int maxBeats) noexcept
{
    numBeats = 0;
    if (numSamples <= 0)
        return 0;

    if (tempo != anchorTempo)
    {
        anchorStep += static_cast<double> (sampleCount - anchorSample) * anchorTempo / (sampleRate * 60.0 / stepsPerBeat);
        anchorSample = sampleCount;
        anchorTempo = tempo;
    }

    const std::int64_t blockEnd = sampleCount + numSamples;
    int count = 0;

    auto offsetOf = [this] (std::int64_t sample) { return static_cast<int> (std::max<std::int64_t> (0, sample - sampleCount)); };
    auto play = [&] (int offset, int pad, float velocity)
    {
        if (count < maxEventsPerBlock)
            events[count++] = { offset, pad, velocity };
    };

    // One thing at a time, in time order: a late hit of a past step, an early hit
    // of the next step, or the next step itself.
    for (;;)
    {
        const double tickTime = stepTime (nextStep);
        const auto tickSample = sampleAt (tickTime);

        int late = -1;
        for (int i = 0; i < numLateHits; ++i)
            if (late < 0 || lateHits[static_cast<size_t> (i)].time < lateHits[static_cast<size_t> (late)].time)
                late = i;
        const auto lateSample = late >= 0 ? sampleAt (lateHits[static_cast<size_t> (late)].time) : tickSample + 1;

        // Early hits can only be in this block if the step is less than half a step away.
        int early = -1;
        auto earlySample = tickSample;
        float earlyVelocity = 0.0f;
        if (nextStep >= 0 && sampleAt (tickTime - 0.5) < blockEnd)
        {
            const auto c = choose (single, bank, bank != nullptr && bank->fillTapped.load (std::memory_order_relaxed));
            if (! willBeWiped (c))
                for (int pad = 0; pad < StepPattern::numPads; ++pad)
                {
                    if ((playedEarly & (1u << pad)) != 0)
                        continue;
                    const auto s = c.pattern->get (pad, c.stepInPattern);
                    if (! s.isOn() || s.nudge >= 0.0f)
                        continue;
                    if (const auto at = sampleAt (tickTime + s.nudge); at < earlySample)
                    {
                        early = pad;
                        earlySample = at;
                        earlyVelocity = accentedVelocity (s);
                    }
                }
        }

        if (late >= 0 && lateSample <= earlySample && lateSample <= tickSample)
        {
            if (lateSample >= blockEnd)
                break;
            play (offsetOf (lateSample), lateHits[static_cast<size_t> (late)].pad, lateHits[static_cast<size_t> (late)].velocity);
            lateHits[static_cast<size_t> (late)] = lateHits[static_cast<size_t> (--numLateHits)];
            continue;
        }

        if (early >= 0)
        {
            if (earlySample >= blockEnd)
                break;
            play (offsetOf (earlySample), early, earlyVelocity);
            playedEarly |= 1u << early;
            continue;
        }

        if (tickSample >= blockEnd)
            break;

        const int offset = offsetOf (tickSample);
        auto click = [&] (std::int64_t stepInPart)
        {
            if (stepInPart % metre.stepsPerClick == 0 && numBeats < maxBeats)
                beats[numBeats++] = { offset, stepInPart % metre.stepsPerBar == 0, nextStep < 0 };
        };

        if (nextStep < 0)
            click (nextStep);
        else
        {
            const auto c = choose (single, bank, bank != nullptr && bank->fillTapped.exchange (false, std::memory_order_relaxed));
            playingPart = c.part;
            sectionStart = c.sectionStart;
            fillActive = c.fill;
            click (nextStep - sectionStart);
            currentStep = c.stepInPattern;
            played[static_cast<size_t> (nextStep) % played.size()] = { nextStep, c.index, c.stepInPattern };

            if (willBeWiped (c))
                wipe (c);

            for (int pad = 0; pad < StepPattern::numPads; ++pad)
            {
                const auto s = c.pattern->get (pad, c.stepInPattern);
                if (! s.isOn() || (playedEarly & (1u << pad)) != 0)
                    continue;
                if (s.nudge <= 0.0f)
                    play (offset, pad, accentedVelocity (s));
                else if (numLateHits < static_cast<int> (lateHits.size()))
                    lateHits[static_cast<size_t> (numLateHits++)] = { tickTime + s.nudge, pad, accentedVelocity (s) };
            }
            playedEarly = 0;
        }
        ++nextStep;
    }

    sampleCount = blockEnd;
    return count;
}

void StepSequencer::recordHit (int pad, float velocity, double samplesAgo) noexcept
{
    if (recordTarget == nullptr || pad < 0 || pad >= StepPattern::numPads || velocity <= 0.0f)
        return;

    const double time = anchorStep + (static_cast<double> (sampleCount - anchorSample) - samplesAgo) / getSamplesPerStep();

    // The nearest step, with swing. A hit just before a step belongs to that step.
    auto step = static_cast<std::int64_t> (std::floor (time)) - 1;
    for (auto s = step + 1; s <= step + 2; ++s)
        if (std::abs (stepTime (s) - time) < std::abs (stepTime (step) - time))
            step = s;
    const double distance = time - stepTime (step);
    if (step < 0 || step > nextStep || (step == 0 && distance < -0.5))
        return; // in the count-in

    int index = 0, stepInPattern = 0;
    if (step == nextStep)
    {
        // The step has not come yet: it must not sound again when it does.
        const auto c = choose (nullptr, recordTarget, recordTarget->fillTapped.load (std::memory_order_relaxed));
        if (willBeWiped (c))
            wipe (c);
        index = c.index;
        stepInPattern = c.stepInPattern;
        playedEarly |= 1u << pad;
    }
    else
    {
        const auto& p = played[static_cast<size_t> (step) % played.size()];
        if (p.step != step)
            return;
        index = p.index;
        stepInPattern = p.stepInPattern;
    }

    const auto nudge = static_cast<float> (std::clamp (distance * (1.0 - quantize), -0.5, 0.5));
    recordTarget->patterns[static_cast<size_t> (index)].set (pad, stepInPattern, { std::min (1.0f, velocity), false, nudge });
}

} // namespace chanticleer
