#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "KitLoader.h"

ChanticleerProcessor::ChanticleerProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Main", juce::AudioChannelSet::stereo(), true))
{
    // The click is a metronome now: it starts off, and the window switches it on.
    clickRunning.store (false);

    kit = loadFactoryKit();

    std::fill (std::begin (padForNote), std::end (padForNote), -1);
    if (kit != nullptr)
        for (size_t i = 0; i < kit->pads.size(); ++i)
            if (const int note = midiNoteForPad (kit->pads[i].name); note >= 0)
                padForNote[note] = static_cast<int> (i);
}

int ChanticleerProcessor::midiNoteForPad (const std::string& padName)
{
    // General MIDI drum map (X2: incoming MIDI notes play pads).
    for (const auto& slot : chanticleer::padSlots)
        if (slot.id == padName)
            return slot.midiNote;
    return -1;
}

bool ChanticleerProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto& out = layouts.getMainOutputChannelSet();
    return out == juce::AudioChannelSet::stereo() || out == juce::AudioChannelSet::mono();
}

void ChanticleerProcessor::prepareToPlay (double sampleRate, int)
{
    // Audio is stopped while this runs, so the voices can be reset safely.
    voices.setKit (kit.get(), sampleRate);
    click.prepare (sampleRate);
    click.setTempo (120.0);
    wasRunning = false;
}

void ChanticleerProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    buffer.clear();

    const int numSamples = buffer.getNumSamples();
    if (buffer.getNumChannels() == 0 || numSamples == 0)
    {
        midi.clear();
        return;
    }

    float* out = buffer.getWritePointer (0);

    // Taps from the window play at the start of this block.
    chanticleer::PadHit hit;
    while (padHits.pop (hit))
        voices.trigger (hit.pad, hit.velocity);

    // MIDI notes play at their exact position in the block.
    int position = 0;
    for (const auto metadata : midi)
    {
        const auto message = metadata.getMessage();
        if (! message.isNoteOn())
            continue;

        const int pad = padForNote[message.getNoteNumber()];
        if (pad < 0)
            continue;

        const int at = juce::jlimit (0, numSamples, metadata.samplePosition);
        if (at > position)
        {
            voices.process (out + position, at - position);
            position = at;
        }
        voices.trigger (pad, message.getFloatVelocity());
    }
    if (position < numSamples)
        voices.process (out + position, numSamples - position);
    midi.clear();

    const bool running = clickRunning.load();
    if (running && ! wasRunning)
        click.reset(); // restart on beat 1 when switched on
    wasRunning = running;
    if (running)
        click.process (out, numSamples);

    for (int ch = 1; ch < buffer.getNumChannels(); ++ch)
        buffer.copyFrom (ch, 0, buffer, 0, 0, numSamples);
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
