#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include "chanticleer/ClickGenerator.h"

#include <atomic>

// The audio side shared by the standalone app and the VST3 plugin.
// Phase 0: plays a metronome click so we can hear that audio works.
class ChanticleerProcessor final : public juce::AudioProcessor
{
public:
    ChanticleerProcessor();

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "Chanticleer"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override {}
    void setStateInformation (const void*, int) override {}

    // Called from the window (message thread); read by the audio thread.
    void setClickRunning (bool shouldRun) noexcept { clickRunning.store (shouldRun); }
    bool isClickRunning() const noexcept { return clickRunning.load(); }

private:
    chanticleer::ClickGenerator click;
    std::atomic<bool> clickRunning { true };
    bool wasRunning = false; // audio thread only

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ChanticleerProcessor)
};
