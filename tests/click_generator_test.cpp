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

    if (failures == 0)
        std::printf ("All click generator tests passed.\n");

    return failures == 0 ? 0 : 1;
}
