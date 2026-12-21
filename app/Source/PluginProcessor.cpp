#include "PluginProcessor.h"
#include "PluginEditor.h"

ChanticleerProcessor::ChanticleerProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Main", juce::AudioChannelSet::stereo(), true))
{
    // The standalone app clicks as soon as it opens. Inside a music program the
    // plugin stays quiet until you press Start click.
    clickRunning.store (wrapperType == wrapperType_Standalone);
}

bool ChanticleerProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto& out = layouts.getMainOutputChannelSet();
    return out == juce::AudioChannelSet::stereo() || out == juce::AudioChannelSet::mono();
}

void ChanticleerProcessor::prepareToPlay (double sampleRate, int)
{
    click.prepare (sampleRate);
    click.setTempo (120.0);
    wasRunning = false;
}

void ChanticleerProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    midi.clear();
    buffer.clear();

    const bool running = clickRunning.load();

    if (running && ! wasRunning)
        click.reset(); // restart on beat 1 when switched on

    wasRunning = running;

    if (! running || buffer.getNumChannels() == 0)
        return;

    // Render the click into the first channel, then copy it to the others.
    click.process (buffer.getWritePointer (0), buffer.getNumSamples());

    for (int ch = 1; ch < buffer.getNumChannels(); ++ch)
        buffer.copyFrom (ch, 0, buffer, 0, 0, buffer.getNumSamples());
}

juce::AudioProcessorEditor* ChanticleerProcessor::createEditor()
{
    return new ChanticleerEditor (*this);
}

// JUCE calls this to create the plugin.
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new ChanticleerProcessor();
}
