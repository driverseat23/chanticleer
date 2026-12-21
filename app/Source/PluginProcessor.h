#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include "chanticleer/ClickGenerator.h"
#include "chanticleer/DrumKit.h"
#include "chanticleer/DrumVoices.h"
#include "chanticleer/PadLayout.h"
#include "chanticleer/StepSequencer.h"
#include "chanticleer/TriggerQueue.h"

#include <atomic>
#include <memory>

// The audio side shared by the standalone app and the VST3 plugin.
// Plays the factory kit (from pad taps and MIDI notes) and a metronome click.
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

    // The loaded kit (nullptr if it failed to load). Read-only after construction.
    const chanticleer::DrumKit* getKit() const noexcept { return kit.get(); }

    // Message thread: play a pad now. Velocity 0 to 1.
    void playPad (int pad, float velocity) noexcept { padHits.push ({ pad, velocity }); }

    // Step patterns (v0.1 step 4). Pattern pads are the 16 slots of PadLayout.h.
    chanticleer::StepPattern& getPattern() noexcept { return pattern; }
    void setPlaying (bool shouldPlay) noexcept { playing.store (shouldPlay); }
    bool isPlaying() const noexcept { return playing.load(); }
    void setTempo (double bpm) noexcept { tempo.store (juce::jlimit (40.0, 240.0, bpm)); }
    double getTempo() const noexcept { return tempo.load(); }
    void setSwing (double amount) noexcept { swing.store (juce::jlimit (0.5, 0.75, amount)); }
    double getSwing() const noexcept { return swing.load(); }
    // The step sounding now, or -1 when stopped.
    int getPlayingStep() const noexcept { return playingStep.load(); }

    // General MIDI drum note for a pad name, or -1.
    static int midiNoteForPad (const std::string& padName);

private:
    std::unique_ptr<chanticleer::DrumKit> kit;
    chanticleer::DrumVoices voices;
    chanticleer::TriggerQueue padHits;
    int padForNote[128];

    int kitPadForSlot[chanticleer::StepPattern::numPads];

    chanticleer::StepPattern pattern;
    chanticleer::StepSequencer sequencer;
    std::array<chanticleer::StepSequencer::Event, chanticleer::StepSequencer::maxEventsPerBlock> stepEvents {};
    std::array<chanticleer::StepSequencer::Beat, 64> beats {};
    std::atomic<bool> playing { false };
    std::atomic<double> tempo { 120.0 }, swing { 0.5 };
    std::atomic<int> playingStep { -1 };
    bool wasPlaying = false; // audio thread only

    chanticleer::ClickGenerator click;
    std::atomic<bool> clickRunning { false };
    bool wasRunning = false; // audio thread only

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ChanticleerProcessor)
};
