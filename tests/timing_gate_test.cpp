// The v0.1 gate's timing test: the whole app's audio (ChanticleerProcessor), not
// just the sequencer, puts every hit on its exact sample. It plays long runs at
// both common sample rates, with fixed and with changing block sizes the way some
// DAWs send them, and checks a section switch on the bar line. Then a speed test:
// the busiest beat with full effects must take a small share of real time.

#include "PluginProcessor.h"

#include <juce_audio_formats/juce_audio_formats.h>

#include <chrono>
#include <cmath>
#include <functional>
#include <cstdio>
#include <random>
#include <vector>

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

constexpr int rimSlot = 14;  // PadLayout.h: rim
constexpr int kickSlot = 12; // kick
constexpr float onsetLevel = 1.0e-3f;

// Plays `seconds` of audio in blocks (fixed size, or random sizes from 1 to
// maxBlock when `varying`) and returns the first channel.
std::vector<float> render (ChanticleerProcessor& p, double rate, double seconds, int maxBlock, bool varying,
                           std::function<void (long long)> beforeBlock = {})
{
    const auto total = static_cast<long long> (rate * seconds);
    std::vector<float> out (static_cast<size_t> (total));
    juce::AudioBuffer<float> buffer (2, maxBlock);
    juce::MidiBuffer midi;
    std::mt19937 random (1234);
    std::uniform_int_distribution<int> size (1, maxBlock);

    long long done = 0;
    while (done < total)
    {
        const int n = static_cast<int> (std::min<long long> (varying ? size (random) : maxBlock, total - done));
        if (beforeBlock)
            beforeBlock (done);
        buffer.setSize (2, n, false, false, true);
        p.processBlock (buffer, midi);
        std::copy (buffer.getReadPointer (0), buffer.getReadPointer (0) + n, out.begin() + done);
        done += n;
    }
    return out;
}

// Start of each sound: the first sample over the onset level after at least
// `quiet` samples under it.
std::vector<long long> onsets (const std::vector<float>& audio, long long quiet)
{
    std::vector<long long> found;
    long long quietRun = quiet;
    for (size_t i = 0; i < audio.size(); ++i)
    {
        if (std::abs (audio[i]) > onsetLevel)
        {
            if (quietRun >= quiet)
                found.push_back (static_cast<long long> (i));
            quietRun = 0;
        }
        else
        {
            ++quietRun;
        }
    }
    return found;
}
// A kit of two short clicks, so that every hit has a sharp start and is over well
// before the next one. The factory kit's drums ring in a long hall.
std::unique_ptr<chanticleer::DrumKit> makeClickKit()
{
    auto kit = std::make_unique<chanticleer::DrumKit>();
    for (const auto* name : { "kick", "rim" })
    {
        chanticleer::DrumPad pad;
        pad.name = name;
        std::vector<float> click (1000);
        for (size_t i = 0; i < click.size(); ++i)
            click[i] = 0.9f * std::exp (-static_cast<float> (i) / 100.0f);
        pad.variations = { click, click };
        kit->pads.push_back (std::move (pad));
    }
    return kit;
}
} // namespace

int main()
{
    juce::ScopedJuceInitialiser_GUI juce; // the kit loader uses JUCE's message thread classes

    // How a single click (on the rim pad) starts and how long it rings, so the tests can find each one.
    long long attack = 0, ringLength = 0;
    {
        ChanticleerProcessor p (makeClickKit());
        p.prepareToPlay (48000.0, 512);
        p.playPad (p.getKit()->findPad ("rim"), 1.0f);
        const auto solo = render (p, 48000.0, 2.0, 512, false);
        attack = -1;
        for (size_t i = 0; i < solo.size(); ++i)
            if (std::abs (solo[i]) > onsetLevel)
            {
                if (attack < 0)
                    attack = static_cast<long long> (i);
                ringLength = static_cast<long long> (i) - attack;
            }
        std::printf ("A click starts %lld samples in and rings for %lld samples\n", attack, ringLength);
        check (attack >= 0 && ringLength < 22000, "a click is over within 0.45 s (the test needs that)");
    }

    // Long runs: a click on every beat, every onset on its exact sample.
    struct Case
    {
        double rate, bpm, minutes;
        int block;
        bool varying;
        const char* name;
    };
    const Case cases[] = {
        { 48000.0, 60.0, 10.0, 512, false, "48 kHz, 60 BPM, blocks of 512, 10 minutes" },
        { 44100.0, 97.0, 10.0, 441, false, "44.1 kHz, 97 BPM, blocks of 441, 10 minutes" },
        { 48000.0, 97.0, 5.0, 2048, true, "48 kHz, 97 BPM, blocks of changing size, 5 minutes" },
        { 44100.0, 113.0, 2.0, 1, false, "44.1 kHz, 113 BPM, blocks of 1 sample, 2 minutes" },
    };

    for (const auto& c : cases)
    {
        ChanticleerProcessor p (makeClickKit());
        p.prepareToPlay (c.rate, c.block);
        for (int step = 0; step < 16; step += 4)
            p.getPattern().set (rimSlot, step, { 1.0f, false });
        p.setTempo (c.bpm);
        p.setPlaying (true);

        const auto audio = render (p, c.rate, c.minutes * 60.0, c.block, c.varying);
        const auto found = onsets (audio, ringLength + 100);
        const double samplesPerBeat = c.rate * 60.0 / c.bpm;
        // Beats that start inside the run: beat i starts at about i * samplesPerBeat.
        size_t expectedCount = 0;
        while (std::floor (static_cast<double> (expectedCount) * samplesPerBeat + 0.5) + static_cast<double> (attack)
               < static_cast<double> (audio.size()))
            ++expectedCount;

        long long worst = 0;
        for (size_t i = 0; i < found.size(); ++i)
        {
            const auto expected = static_cast<long long> (std::floor (static_cast<double> (i) * samplesPerBeat + 0.5)) + attack;
            worst = std::max (worst, std::abs (found[i] - expected));
        }
        std::printf ("%s: %zu hits, worst error %lld samples\n", c.name, found.size(), worst);
        check (found.size() == expectedCount && worst == 0, c.name);
    }

    // Sections: a tapped section takes over exactly on the next bar line.
    {
        ChanticleerProcessor p (makeClickKit());
        p.prepareToPlay (48000.0, 300);
        p.getPattern (0).set (kickSlot, 0, { 1.0f, false }); // intro: kick on beat 1
        p.getPattern (1).set (rimSlot, 0, { 1.0f, false });  // verse: rim on beat 1
        p.setTempo (120.0); // 96000 samples a bar
        p.setPlaying (true);
        const auto audio = render (p, 48000.0, 4.5, 300, false, [&p] (long long at)
        {
            if (at >= 100000 && p.getQueuedSection() == 0)
                p.queueSection (1); // tapped during bar 2
        });
        // The rim must start exactly on bar 3 (sample 192000) and not before.
        bool silentBefore = true;
        for (long long i = 192000 - 2000; i < 192000 + attack; ++i)
            silentBefore = silentBefore && std::abs (audio[static_cast<size_t> (i)]) < onsetLevel;
        check (silentBefore && std::abs (audio[static_cast<size_t> (192000 + attack)]) > onsetLevel,
               "the new section starts exactly on the bar line after the tap");
    }

    // Level of an ordinary beat (kick, snare, hats at the default loudness), for the report.
    {
        ChanticleerProcessor p;
        p.prepareToPlay (48000.0, 512);
        const auto v = chanticleer::StepPattern::defaultVelocity;
        for (int step = 0; step < 16; step += 2)
            p.getPattern().set (8, step, { v, false });   // closed hat on eighths
        p.getPattern().set (kickSlot, 0, { v, false });
        p.getPattern().set (kickSlot, 8, { v, false });
        p.getPattern().set (13, 4, { v, false });          // snare on 2 and 4
        p.getPattern().set (13, 12, { v, false });
        p.setPlaying (true);
        const auto audio = render (p, 48000.0, 4.0, 512, false);
        float peak = 0.0f;
        for (const auto x : audio)
            peak = std::max (peak, std::abs (x));
        std::printf ("An ordinary beat peaks at %.2f (1.00 is the most a sound card takes)\n", peak);
    }

    // Safety limiter: a simple beat with the effects pad pushed (the code review's
    // case) never goes over full scale, and an ordinary beat passes through untouched.
    // With CHANTICLEER_RENDER_DIR set it also writes before/after WAVs to listen to.
    {
        struct Setting
        {
            float space, grit;
            const char* name;
        };
        const Setting settings[] = { { 0.0f, 0.0f, "untouched" }, { 1.0f, 0.0f, "full-space" }, { 1.0f, 1.0f, "full-space-and-grit" } };
        const auto renderDir = juce::SystemStats::getEnvironmentVariable ("CHANTICLEER_RENDER_DIR", {});

        for (const auto& setting : settings)
        {
            std::vector<float> versions[2][2]; // [limiter off/on][left/right]
            for (int on = 0; on < 2; ++on)
            {
                ChanticleerProcessor p;
                p.prepareToPlay (48000.0, 512);
                const auto v = chanticleer::StepPattern::defaultVelocity;
                for (int step = 0; step < 16; step += 2)
                    p.getPattern().set (8, step, { v, false });
                p.getPattern().set (kickSlot, 0, { v, false });
                p.getPattern().set (kickSlot, 8, { v, false });
                p.getPattern().set (kickSlot, 10, { v, false });
                p.getPattern().set (13, 4, { v, false });
                p.getPattern().set (13, 12, { v, false });
                p.getEffects().setSpace (setting.space);
                p.getEffects().setGrit (setting.grit);
                p.setLimiterOn (on == 1);
                p.setPlaying (true);

                juce::AudioBuffer<float> buffer (2, 512);
                juce::MidiBuffer midi;
                for (int block = 0; block < 48000 * 8 / 512; ++block)
                {
                    p.processBlock (buffer, midi);
                    for (int ch = 0; ch < 2; ++ch)
                        versions[on][ch].insert (versions[on][ch].end(), buffer.getReadPointer (ch), buffer.getReadPointer (ch) + 512);
                }
            }

            float peakOff = 0.0f, peakOn = 0.0f;
            bool same = true;
            for (int ch = 0; ch < 2; ++ch)
                for (size_t i = 0; i < versions[0][ch].size(); ++i)
                {
                    peakOff = std::max (peakOff, std::abs (versions[0][ch][i]));
                    peakOn = std::max (peakOn, std::abs (versions[1][ch][i]));
                    same = same && versions[0][ch][i] == versions[1][ch][i];
                }
            std::printf ("Limiter, effects pad %s: peak %.2f without, %.2f with\n", setting.name, peakOff, peakOn);
            check (peakOn <= 1.0f, "with the limiter the output never goes over full scale");
            if (peakOff < chanticleer::SafetyLimiter::ceiling)
                check (same, "a beat that does not reach the ceiling passes through the limiter untouched");

            if (renderDir.isNotEmpty())
                for (int on = 0; on < 2; ++on)
                {
                    juce::AudioBuffer<float> audio (2, static_cast<int> (versions[on][0].size()));
                    for (int ch = 0; ch < 2; ++ch)
                        audio.copyFrom (ch, 0, versions[on][ch].data(), audio.getNumSamples());
                    const auto file = juce::File (renderDir).getChildFile (juce::String (setting.name) + (on == 1 ? "-after" : "-before") + ".wav");
                    file.deleteFile();
                    juce::WavAudioFormat wav;
                    if (auto writer = std::unique_ptr<juce::AudioFormatWriter> (wav.createWriterFor (new juce::FileOutputStream (file), 48000.0, 2, 24, {}, 0)))
                        writer->writeFromAudioSampleBuffer (audio, 0, audio.getNumSamples());
                }
        }
    }

    // Speed: every pad on every step, accents, full space and grit, metronome on.
    {
        ChanticleerProcessor p;
        p.prepareToPlay (48000.0, 128);
        for (int slot = 0; slot < chanticleer::StepPattern::numPads; ++slot)
            for (int step = 0; step < 16; ++step)
                p.getPattern().set (slot, step, { 1.0f, step % 4 == 0 });
        p.setTempo (240.0);
        p.getEffects().setSpace (1.0f);
        p.getEffects().setGrit (1.0f);
        p.setClickRunning (true);
        p.setPlaying (true);

        const double seconds = 20.0;
        const auto start = std::chrono::steady_clock::now();
        const auto audio = render (p, 48000.0, seconds, 128, false);
        const double took = std::chrono::duration<double> (std::chrono::steady_clock::now() - start).count();

        float peak = 0.0f;
        bool finite = true;
        for (const auto x : audio)
        {
            finite = finite && std::isfinite (x);
            peak = std::max (peak, std::abs (x));
        }
        std::printf ("Speed: %.1f s of the busiest beat took %.2f s (%.1f%% of real time), peak %.2f\n",
                     seconds, took, 100.0 * took / seconds, peak);
        check (finite, "the busiest beat stays a valid signal");
        check (took < seconds * 0.25, "the busiest beat with full effects uses under a quarter of real time");
    }

    if (failures == 0)
        std::printf ("All timing gate tests passed.\n");
    return failures == 0 ? 0 : 1;
}
