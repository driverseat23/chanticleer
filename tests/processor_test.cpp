// Tests for the audio side of the app and plugin (ChanticleerProcessor):
// stereo and mono output, the start/stop switch, and empty blocks.

#include "PluginProcessor.h"

#include <cstdio>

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

bool isSilent (const juce::AudioBuffer<float>& buffer)
{
    for (int ch = 0; ch < buffer.getNumChannels(); ++ch)
        if (buffer.getMagnitude (ch, 0, buffer.getNumSamples()) > 0.0f)
            return false;

    return true;
}
} // namespace

int main()
{
    juce::MidiBuffer midi;

    // Outside the standalone app (here, and in a music program) the click starts off.
    {
        ChanticleerProcessor processor;
        check (! processor.isClickRunning(), "plugin starts with the click off");

        processor.prepareToPlay (48000.0, 512);
        juce::AudioBuffer<float> buffer (2, 512);
        buffer.setSample (0, 10, 1.0f); // junk from the host must be cleared
        processor.processBlock (buffer, midi);
        check (isSilent (buffer), "silent while the click is off");
    }

    // Stereo: both channels carry the same click, starting on the first block.
    {
        ChanticleerProcessor processor;
        processor.prepareToPlay (48000.0, 512);
        processor.setClickRunning (true);

        juce::AudioBuffer<float> buffer (2, 512);
        processor.processBlock (buffer, midi);

        check (buffer.getMagnitude (0, 0, 512) > 0.1f, "click sounds in the first block");
        bool same = true;
        for (int i = 0; i < 512; ++i)
            same = same && buffer.getSample (0, i) == buffer.getSample (1, i);
        check (same, "left and right are identical");

        // An empty block must not crash.
        juce::AudioBuffer<float> empty (2, 0);
        processor.processBlock (empty, midi);

        // Switching off silences the next block.
        processor.setClickRunning (false);
        processor.processBlock (buffer, midi);
        check (isSilent (buffer), "silent after switching off");
    }

    // Mono output works too.
    {
        ChanticleerProcessor processor;
        juce::AudioProcessor::BusesLayout mono;
        mono.outputBuses.add (juce::AudioChannelSet::mono());
        check (processor.setBusesLayout (mono), "mono output accepted");

        processor.prepareToPlay (44100.0, 256);
        processor.setClickRunning (true);
        juce::AudioBuffer<float> buffer (1, 256);
        processor.processBlock (buffer, midi);
        check (buffer.getMagnitude (0, 0, 256) > 0.1f, "click sounds in mono");
    }

    if (failures == 0)
        std::printf ("All processor tests passed.\n");

    return failures == 0 ? 0 : 1;
}
