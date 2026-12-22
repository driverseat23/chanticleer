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
    std::fill (std::begin (kitPadForSlot), std::end (kitPadForSlot), -1);
    if (kit != nullptr)
    {
        for (size_t i = 0; i < kit->pads.size(); ++i)
            if (const int note = midiNoteForPad (kit->pads[i].name); note >= 0)
                padForNote[note] = static_cast<int> (i);

        for (size_t s = 0; s < chanticleer::padSlots.size(); ++s)
            kitPadForSlot[s] = kit->findPad (std::string (chanticleer::padSlots[s].id));
    }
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
    // Audio is stopped while this runs, so everything can be reset safely.
    voices.setKit (kit.get(), sampleRate);
    sequencer.prepare (sampleRate);
    click.prepare (sampleRate);
    click.setTempo (tempo.load());
    wasRunning = false;
    wasPlaying = false;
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

    // Transport: Play starts the pattern from step 1, with the click on its beats.
    const bool isPlayingNow = playing.load();
    if (isPlayingNow && ! wasPlaying)
        sequencer.reset();
    wasPlaying = isPlayingNow;

    sequencer.setTempo (tempo.load());
    sequencer.setSwing (swing.load());
    click.setTempo (tempo.load());

    int numSteps = 0, numBeats = 0;
    if (isPlayingNow)
        numSteps = sequencer.process (bank, numSamples, stepEvents.data(), beats.data(), numBeats, static_cast<int> (beats.size()));
    playingStep.store (isPlayingNow ? sequencer.getCurrentStep() : -1);
    playingSection.store (isPlayingNow ? sequencer.getPlayingSection() : -1);
    fillPlaying.store (isPlayingNow && sequencer.isFillPlaying());
    const auto muted = mutedGroups.load();

    // Taps from the window play at the start of this block.
    chanticleer::PadHit hit;
    while (padHits.pop (hit))
        voices.trigger (hit.pad, hit.velocity);

    // Pattern steps and MIDI notes play at their exact sample position, in time order.
    auto midiIt = midi.begin();
    int stepIndex = 0, position = 0;

    auto renderUpTo = [&] (int at)
    {
        if (at > position)
        {
            voices.process (out + position, at - position);
            position = at;
        }
    };

    for (;;)
    {
        while (midiIt != midi.end() && ! (*midiIt).getMessage().isNoteOn())
            ++midiIt;

        const int midiAt = midiIt != midi.end() ? juce::jlimit (0, numSamples - 1, (*midiIt).samplePosition) : numSamples;
        const int stepAt = stepIndex < numSteps ? stepEvents[static_cast<size_t> (stepIndex)].offset : numSamples;
        if (midiAt == numSamples && stepAt == numSamples)
            break;

        if (stepAt <= midiAt)
        {
            const auto& e = stepEvents[static_cast<size_t> (stepIndex++)];
            const auto family = static_cast<unsigned> (chanticleer::padSlots[static_cast<size_t> (e.pad)].family);
            if ((muted & (1u << family)) != 0)
                continue;
            renderUpTo (e.offset);
            voices.trigger (kitPadForSlot[e.pad], e.velocity);
        }
        else
        {
            const auto message = (*midiIt).getMessage();
            ++midiIt;
            renderUpTo (midiAt);
            voices.trigger (padForNote[message.getNoteNumber()], message.getFloatVelocity());
        }
    }
    renderUpTo (numSamples);
    midi.clear();

    // Metronome: on the pattern's beats while playing, free-running when stopped.
    const bool clickOn = clickRunning.load();
    if (isPlayingNow)
    {
        int at = 0;
        for (int b = 0; b < numBeats; ++b)
        {
            const auto& beat = beats[static_cast<size_t> (b)];
            click.render (out + at, beat.offset - at);
            at = beat.offset;
            if (clickOn)
                click.trigger (beat.firstOfBar);
        }
        click.render (out + at, numSamples - at);
        wasRunning = false;
    }
    else if (clickOn)
    {
        if (! wasRunning)
            click.reset(); // restart on beat 1 when switched on
        click.process (out, numSamples);
        wasRunning = true;
    }
    else
    {
        wasRunning = false;
    }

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
