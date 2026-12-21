// Timing tests for step patterns: every hit must land on its exact sample,
// whatever the block size, with swing, tempo changes and hours of playing.

#include "chanticleer/StepSequencer.h"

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

struct Hit
{
    long long sample;
    int pad;
    float velocity;
};

// Plays the pattern for totalSamples in blocks of blockSize and returns every hit
// with its absolute sample position.
std::vector<Hit> run (StepSequencer& seq, const StepPattern& pattern, long long totalSamples, int blockSize,
                      std::vector<long long>* beatSamples = nullptr)
{
    std::vector<Hit> hits;
    std::vector<StepSequencer::Event> events (StepSequencer::maxEventsPerBlock);
    StepSequencer::Beat beats[64];
    long long done = 0;
    while (done < totalSamples)
    {
        const int n = static_cast<int> (std::min<long long> (blockSize, totalSamples - done));
        int numBeats = 0;
        const int count = seq.process (pattern, n, events.data(), beats, numBeats, 64);
        for (int i = 0; i < count; ++i)
            hits.push_back ({ done + events[static_cast<size_t> (i)].offset, events[static_cast<size_t> (i)].pad, events[static_cast<size_t> (i)].velocity });
        if (beatSamples != nullptr)
            for (int b = 0; b < numBeats; ++b)
                beatSamples->push_back (done + beats[b].offset);
        done += n;
    }
    return hits;
}
} // namespace

int main()
{
    // Pattern storage: velocity, accent, off.
    {
        StepPattern p;
        check (! p.get (0, 0).isOn(), "a new pattern is empty");
        p.set (3, 5, { 1.0f, true });
        check (p.get (3, 5).isOn() && p.get (3, 5).accent && p.get (3, 5).velocity == 1.0f, "a step keeps velocity and accent");
        p.set (3, 5, { 0.5f, false });
        check (std::abs (p.get (3, 5).velocity - 64.0f / 127.0f) < 1e-6f && ! p.get (3, 5).accent, "velocity is stored in 127 levels");
        p.set (3, 5, {});
        check (! p.get (3, 5).isOn(), "a step can be switched off");
        p.set (99, 0, { 1.0f, false }); // out of range: ignored, no crash
        check (! p.get (99, 0).isOn(), "out-of-range pads are ignored");
    }

    // Four on the floor at 120 BPM, 48 kHz: one hit every 24000 samples exactly,
    // whatever the block size.
    {
        StepPattern p;
        for (int s = 0; s < 16; s += 4)
            p.set (12, s, { StepPattern::defaultVelocity, false });

        for (int block : { 1, 64, 441, 512, 4096 })
        {
            StepSequencer seq;
            seq.prepare (48000.0);
            seq.setTempo (120.0);
            const auto hits = run (seq, p, 48000LL * 8, block);
            bool exact = hits.size() == 16;
            for (size_t i = 0; i < hits.size(); ++i)
                exact = exact && hits[i].sample == static_cast<long long> (i) * 24000 && hits[i].pad == 12;
            check (exact, "quarter notes land on exact samples for every block size");
        }
    }

    // Swing 66%: every second sixteenth is late by (0.66 - 0.5) x 2 x one step.
    {
        StepPattern p;
        for (int s = 0; s < 16; ++s)
            p.set (8, s, { StepPattern::defaultVelocity, false });
        StepSequencer seq;
        seq.prepare (48000.0);
        seq.setTempo (100.0);
        seq.setSwing (0.66);
        const double stepLength = 48000.0 * 60.0 / 100.0 / 4.0; // 7200 samples
        const auto hits = run (seq, p, static_cast<long long> (stepLength * 16), 256);
        bool ok = hits.size() == 16;
        for (size_t i = 0; ok && i < hits.size(); ++i)
        {
            const double expected = static_cast<double> (i) * stepLength + (i % 2 == 1 ? 0.32 * stepLength : 0.0);
            ok = std::llabs (hits[i].sample - std::llround (expected)) <= 1;
        }
        check (ok, "swing delays the off-beat sixteenths by the right amount");
    }

    // No drift: a beat at 97 BPM on 44.1 kHz for an hour stays on the ideal grid.
    {
        StepPattern p;
        p.set (12, 0, { 1.0f, false });
        StepSequencer seq;
        seq.prepare (44100.0);
        seq.setTempo (97.0);
        const long long hour = 44100LL * 3600;
        const auto hits = run (seq, p, hour, 480);
        const double barLength = 44100.0 * 60.0 / 97.0 * 4.0;
        double worst = 0.0;
        for (size_t i = 0; i < hits.size(); ++i)
            worst = std::max (worst, std::abs (static_cast<double> (hits[i].sample) - static_cast<double> (i) * barLength));
        check (hits.size() == static_cast<size_t> (std::ceil (static_cast<double> (hour) / barLength)), "an hour has the right number of bars");
        check (worst <= 1.0, "no drift after an hour (within one sample)");
    }

    // Accents are louder; full velocity stays at full.
    {
        check (StepSequencer::accentedVelocity ({ StepPattern::defaultVelocity, true }) > StepPattern::defaultVelocity + 0.15f, "an accent plays louder");
        check (StepSequencer::accentedVelocity ({ 1.0f, true }) == 1.0f, "an accent never goes past full");
    }

    // Beats for the metronome: every 4 steps, with the bar's first beat marked.
    {
        StepPattern p;
        StepSequencer seq;
        seq.prepare (48000.0);
        seq.setTempo (120.0);
        std::vector<long long> beats;
        run (seq, p, 48000LL * 4, 333, &beats);
        bool ok = beats.size() == 8;
        for (size_t i = 0; ok && i < beats.size(); ++i)
            ok = beats[i] == static_cast<long long> (i) * 24000;
        check (ok, "metronome beats land on the quarter notes");
    }

    // A tempo change keeps the place in the bar: no skipped or doubled steps.
    {
        StepPattern p;
        for (int s = 0; s < 16; ++s)
            p.set (0, s, { 1.0f, false });
        StepSequencer seq;
        seq.prepare (48000.0);
        seq.setTempo (120.0);
        auto first = run (seq, p, 48000, 512);  // 1 second = 8 steps
        seq.setTempo (60.0);
        auto second = run (seq, p, 48000, 512); // 1 second = 4 more steps
        check (first.size() == 8 && second.size() == 4, "tempo changes neither skip nor double steps");
        check (seq.getCurrentStep() == 11, "the play light follows the steps");

        seq.reset();
        auto again = run (seq, p, 100, 100);
        check (again.size() == 1 && again[0].sample == 0, "Play after Stop starts from step 1");
    }

    // Pattern length: a 12-step pattern loops after 12 steps.
    {
        StepPattern p;
        p.setLength (12);
        p.set (0, 0, { 1.0f, false });
        StepSequencer seq;
        seq.prepare (48000.0);
        seq.setTempo (120.0);
        const auto hits = run (seq, p, 6000LL * 36, 1000);
        check (hits.size() == 3 && hits[1].sample == 6000LL * 12, "a shorter pattern loops at its own length");
    }

    if (failures == 0)
        std::printf ("All step sequencer tests passed.\n");
    return failures == 0 ? 0 : 1;
}
