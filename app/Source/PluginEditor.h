#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

class ChanticleerProcessor;

// Phase 0 window: the name and one big, finger-sized button that starts and stops the click.
class ChanticleerEditor final : public juce::AudioProcessorEditor
{
public:
    explicit ChanticleerEditor (ChanticleerProcessor&);

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void updateButton();

    ChanticleerProcessor& processor;
    juce::TextButton clickButton;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ChanticleerEditor)
};
