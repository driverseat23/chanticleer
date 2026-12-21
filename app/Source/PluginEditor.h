#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include <memory>
#include <vector>

class ChanticleerProcessor;

// v0.1 step 2 window: one tap pad per sound of the factory kit, so the kit can be
// judged by ear, and a metronome switch. The full 4x4 Play mode comes in step 3.
class ChanticleerEditor final : public juce::AudioProcessorEditor
{
public:
    explicit ChanticleerEditor (ChanticleerProcessor&);
    ~ChanticleerEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    class TapPad;

    void updateClickButton();

    ChanticleerProcessor& processor;
    juce::TextButton clickButton;
    std::vector<std::unique_ptr<TapPad>> pads;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ChanticleerEditor)
};
