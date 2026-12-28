#include "chanticleer/StepSequencer.h"
#include "chanticleer/SongPlan.h"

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

void StepSequencer::setTempo (double bpm) noexcept
{
    wantedTempo = std::clamp (bpm, 40.0, 240.0);
    if (song == nullptr || blockTempo <= 0.0)
        tempo = wantedTempo;
}
void StepSequencer::setSwing (double amount) noexcept { swing = std::clamp (amount, 0.5, 0.75); }
void StepSequencer::setMetre (int index) noexcept { metre = metres[static_cast<size_t> (std::clamp (index, 0, static_cast<int> (metres.size()) - 1))]; }

void StepSequencer::reset (int countInSteps) noexcept
{
    tempo = wantedTempo;
    blockTempo = 0.0;
    songBar = -1;
    barStart = 0;
    songEnded = false;
    songMutes = 0;
    songSpace = songGrit = 0.0f;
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
    // nextStep is the step after the one sounding: -15 to -12 is the first block in 4/4.
    const int block = metre.stepsPerBlock;
    return nextStep > 0 ? 0 : static_cast<int> (std::min<std::int64_t> (metre.stepsPerBar / block, (block - nextStep) / block));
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
    if (bank != nullptr && song != nullptr)
    {
        chooseFromSong (c, *bank, bank->fillHeld.load (std::memory_order_relaxed) || fillTapped);
    }
    else if (bank != nullptr)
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

void StepSequencer::chooseFromSong (Choice& c, const PatternBank& bank, bool fillWanted) const noexcept
{
    const int numBars = song->getNumBars();
    c.songBar = songBar;
    c.barStart = barStart;
    c.newBar = songBar < 0 || nextStep - barStart >= metre.stepsPerBar;
    if (c.newBar)
    {
        // An edit while it plays may have made the song shorter than the loop.
        const int to = std::min (loopTo, numBars);
        c.songBar = songBar < 0 ? songStart : songBar + 1;
        if (songBar >= 0 && c.songBar == to && loopFrom >= 0 && loopFrom < to)
            c.songBar = loopFrom;
        c.barStart = nextStep;
        c.fill = false;
        c.ended = c.songBar < 0 || c.songBar >= numBars;
    }

    if (c.songBar >= 0 && c.songBar < numBars)
    {
        const auto place = song->locate (c.songBar);
        const auto& block = song->getBlocks()[static_cast<size_t> (place.block)];
        if (c.newBar)
        {
            c.part = std::clamp (block.part, 0, PatternBank::numParts - 1);
            c.sectionStart = nextStep - static_cast<std::int64_t> (place.barInBlock) * metre.stepsPerBar;
        }
        const int step = place.barInBlock * metre.stepsPerBar + static_cast<int> (nextStep - c.barStart);
        if (block.fillAtEnd && place.barInBlock == block.bars - 1)
            c.fill = true;
        for (const auto& f : block.fills)
            if (step >= f.from && step < f.to)
                c.fill = true;
    }
    if (fillWanted)
        c.fill = true;

    c.index = c.fill ? PatternBank::fill : c.part;
    c.pattern = &bank.patterns[static_cast<size_t> (c.index)];
}

double StepSequencer::getSongPosition() const noexcept
{
    if (songBar < 0)
        return -1.0;
    return songBar + std::clamp (static_cast<double> (nextStep - 1 - barStart) / metre.stepsPerBar, 0.0, 1.0);
}

void StepSequencer::setTempoNow (double bpm, std::int64_t sample, double step) noexcept
{
    anchorSample = sample;
    anchorStep = step;
    anchorTempo = tempo = bpm;
}

void StepSequencer::recordMove (Event::Kind kind, int number, float a, float b, double samplesAgo) noexcept
{
    if (performance == nullptr || nextStep <= 0)
        return;

    const double time = anchorStep + (static_cast<double> (sampleCount - anchorSample) - samplesAgo) / getSamplesPerStep();
    const bool isHit = kind == Event::Kind::played;
    if (isHit && time < -0.5)
        return; // in the count-in

    // Between which two steps, and how far, with swing.
    auto step = static_cast<std::int64_t> (std::floor (time));
    if (stepTime (step) > time)
        --step;
    double position = static_cast<double> (step) + (time - stepTime (step)) / (stepTime (step + 1) - stepTime (step));
    if (isHit)
        position += (std::round (position) - position) * quantize;
    position = std::max (0.0, position);
    step = static_cast<std::int64_t> (std::floor (position));

    using Kind = PerformanceRecorder::Kind;
    performance->add (step, position - static_cast<double> (step),
                      isHit ? Kind::hit : kind == Event::Kind::mutes ? Kind::mutes : Kind::effects, number, a, b);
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

    if (songEnded)
        return 0;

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
            if (! c.ended && ! willBeWiped (c))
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
            const auto& hit = lateHits[static_cast<size_t> (late)];
            if (count < maxEventsPerBlock)
                events[count++] = { offsetOf (lateSample), hit.pad, hit.velocity, hit.kind, hit.second };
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
                beats[numBeats++] = { offset, stepInPart % metre.accentEvery == 0, nextStep < 0 };
        };

        if (nextStep < 0)
            click (nextStep);
        else
        {
            const auto c = choose (single, bank, bank != nullptr && bank->fillTapped.exchange (false, std::memory_order_relaxed));
            if (c.ended)
            {
                songEnded = true;
                break;
            }
            if (performance != nullptr)
            {
                using Kind = PerformanceRecorder::Kind;
                if (nextStep == 0 || c.part != playingPart)
                    performance->add (nextStep, 0.0, Kind::part, c.part);
                if (c.fill != (nextStep > 0 && fillActive))
                    performance->add (nextStep, 0.0, c.fill ? Kind::fillOn : Kind::fillOff);
            }
            songBar = c.songBar;
            barStart = c.barStart;
            playingPart = c.part;
            sectionStart = c.sectionStart;
            fillActive = c.fill;
            click (nextStep - sectionStart);
            currentStep = c.stepInPattern;
            played[static_cast<size_t> (nextStep) % played.size()] = { nextStep, c.index, c.stepInPattern };

            if (song != nullptr && c.songBar >= 0 && c.songBar < song->getNumBars())
            {
                const auto place = song->locate (c.songBar);
                const auto& block = song->getBlocks()[static_cast<size_t> (place.block)];
                const int step = place.barInBlock * metre.stepsPerBar + static_cast<int> (nextStep - c.barStart);
                if (c.newBar)
                {
                    blockTempo = block.tempo;
                    if (const double bpm = blockTempo > 0.0 ? std::clamp (blockTempo, 40.0, 240.0) : wantedTempo; bpm != tempo)
                        setTempoNow (bpm, tickSample, tickTime);

                    // The mutes and effects as they are here, also after a jump or an edit.
                    int mutes = block.mutes;
                    float space = block.space, grit = block.grit;
                    for (const auto& m : block.moves)
                    {
                        if (m.at > step)
                            break;
                        if (m.kind == SongMove::Kind::mutes)
                            mutes = m.number;
                        else if (m.kind == SongMove::Kind::effects)
                        {
                            space = m.a;
                            grit = m.b;
                        }
                    }
                    if (mutes != songMutes && count < maxEventsPerBlock)
                        events[count++] = { offset, mutes, 0.0f, Event::Kind::mutes, 0.0f };
                    if ((space != songSpace || grit != songGrit) && count < maxEventsPerBlock)
                        events[count++] = { offset, 0, space, Event::Kind::effects, grit };
                    songMutes = mutes;
                    songSpace = space;
                    songGrit = grit;
                }

                // The moves from here to the next step.
                const double gap = stepTime (nextStep + 1) - tickTime;
                auto m = std::lower_bound (block.moves.begin(), block.moves.end(), static_cast<double> (step),
                                           [] (const SongMove& move, double at) { return move.at < at; });
                for (; m != block.moves.end() && m->at < step + 1; ++m)
                {
                    const double time = tickTime + (m->at - step) * gap;
                    const bool now = m->at <= step;
                    if (m->kind == SongMove::Kind::hit)
                    {
                        if (numLateHits < static_cast<int> (lateHits.size()))
                            lateHits[static_cast<size_t> (numLateHits++)] = { time, m->number, m->a, Event::Kind::played, 0.0f };
                        continue;
                    }
                    const bool isMutes = m->kind == SongMove::Kind::mutes;
                    if (isMutes)
                        songMutes = m->number;
                    else
                    {
                        songSpace = m->a;
                        songGrit = m->b;
                    }
                    if (now && c.newBar)
                        continue; // sent above
                    const auto kind = isMutes ? Event::Kind::mutes : Event::Kind::effects;
                    if (now && count < maxEventsPerBlock)
                        events[count++] = { offset, m->number, m->a, kind, m->b };
                    else if (! now && numLateHits < static_cast<int> (lateHits.size()))
                        lateHits[static_cast<size_t> (numLateHits++)] = { time, m->number, m->a, kind, m->b };
                }
            }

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
