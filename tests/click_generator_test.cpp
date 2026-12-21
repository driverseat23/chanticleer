// Tests for the Phase 0 click: it must land on the beat, at the right tempo, stay
// within a safe level and be silent between beats.

#include "chanticleer/ClickGenerator.h"

#include <cmath>
#include <cstdio>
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

// Returns the sample positions where a click starts (silence followed by sound).
std::vector<int> findOnsets (const std::vector<float>& buffer)
{
    std::vector<int> onsets;
    int quietRun = 1000;

    for (int i = 0; i < static_cast<int> (buffer.size()); ++i)
    {
        if (std::abs (buffer[(size_t) i]) > 1.0e-6f)
        {
            if (quietRun >= 100)
                onsets.push_back (i);
            quietRun = 0;
        }
        else
        {
            ++quietRun;
        }
    }

    return onsets;
}

std::vector<float> render (double sampleRate, double bpm, int numSamples, int blockSize)
{
    chanticleer::ClickGenerator click;
    click.prepare (sampleRate);
    click.setTempo (bpm);
    click.reset();

    std::vector<float> buffer ((size_t) numSamples, 0.0f);

    for (int start = 0; start < numSamples; start += blockSize)
    {
        const int n = (start + blockSize <= numSamples) ? blockSize : numSamples - start;
        click.process (buffer.data() + start, n);
    }

    return buffer;
}
} // namespace

int main()
{
    // 120 BPM at 48 kHz: one beat every 24000 samples. Two seconds holds four beats.
    {
        const auto buffer = render (48000.0, 120.0, 96000, 512);
        // The click starts with sin(0) = 0, so the first sounding sample is sample 1.
        const auto onsets = findOnsets (buffer);

        check (onsets.size() == 4, "four clicks in two seconds at 120 BPM");

        for (size_t i = 0; i < onsets.size(); ++i)
            check (std::abs (onsets[i] - static_cast<int> (i) * 24000 - 1) <= 1, "click lands on the beat");
    }

    // The block size the host uses must not change the result.
    {
        const auto a = render (44100.0, 97.0, 200000, 64);
        const auto b = render (44100.0, 97.0, 200000, 1013);
        check (a == b, "output does not depend on block size");
    }

    // Level stays safely below full scale, and the first beat is accented (louder).
    {
        const auto buffer = render (48000.0, 120.0, 96000, 480);
        float peakAll = 0.0f, peakBeat1 = 0.0f, peakBeat2 = 0.0f;

        for (int i = 0; i < 96000; ++i)
        {
            const float v = std::abs (buffer[(size_t) i]);
            peakAll = v > peakAll ? v : peakAll;
            if (i < 2000) peakBeat1 = v > peakBeat1 ? v : peakBeat1;
            if (i >= 24000 && i < 26000) peakBeat2 = v > peakBeat2 ? v : peakBeat2;
        }

        check (peakAll < 0.6f, "peak level stays below 0.6");
        check (peakBeat1 > peakBeat2, "first beat of the bar is louder");
        check (buffer[12000] == 0.0f, "silence between beats");
    }

    // Over three minutes at a tempo whose beat is not a whole number of samples,
    // the clicks must not drift: beat N stays within one sample of N * beat length.
    {
        const double rate = 44100.0, bpm = 97.0;
        const double samplesPerBeat = rate * 60.0 / bpm;
        const int length = static_cast<int> (rate * 180.0);
        const auto buffer = render (rate, bpm, length, 441);
        const auto onsets = findOnsets (buffer);

        check (onsets.size() == static_cast<size_t> (std::ceil (length / samplesPerBeat)), "right number of clicks over three minutes");

        bool allOnTime = true;
        for (size_t n = 0; n < onsets.size(); ++n)
            if (std::abs (onsets[n] - (n * samplesPerBeat + 1.0)) > 1.0)
                allOnTime = false;

        check (allOnTime, "no timing drift over three minutes at 97 BPM");
    }

    // A sample-rate change (prepare called again) keeps the beat right at the new rate.
    {
        chanticleer::ClickGenerator click;
        click.prepare (44100.0);
        click.setTempo (120.0);
        std::vector<float> scratch (1000, 0.0f);
        click.process (scratch.data(), 1000); // leaves a click sounding at the old rate

        click.prepare (96000.0);
        check (click.getSamplesPerBeat() == 48000.0, "beat length follows the new sample rate");

        std::vector<float> buffer (96000, 0.0f);
        click.process (buffer.data(), 96000);
        const auto onsets = findOnsets (buffer);
        check (onsets.size() == 2 && onsets[0] == 1 && onsets[1] == 48001, "clicks land on the beat after a sample-rate change");
    }

    // A zero-length block does nothing and does not move the beat.
    {
        chanticleer::ClickGenerator a, b;
        a.prepare (48000.0);
        b.prepare (48000.0);
        float dummy = 0.0f;
        a.process (&dummy, 0);
        check (dummy == 0.0f, "zero-length block writes nothing");

        std::vector<float> x (30000, 0.0f), y (30000, 0.0f);
        a.process (x.data(), 30000);
        b.process (y.data(), 30000);
        check (x == y, "zero-length block does not shift timing");
    }

    if (failures == 0)
        std::printf ("All click generator tests passed.\n");

    return failures == 0 ? 0 : 1;
}
