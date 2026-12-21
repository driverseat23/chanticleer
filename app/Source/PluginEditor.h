#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include <array>
#include <memory>

class ChanticleerProcessor;

// Play mode, v0.1 step 3: the 4x4 pads from the screen sketch. Several fingers
// at once, loudness by where the pad is hit (U1 to U4) and keyboard keys (U5).
// The sections, effects pad and mutes on the right arrive in step 5.
class ChanticleerEditor final : public juce::AudioProcessorEditor
{
public:
    explicit ChanticleerEditor (ChanticleerProcessor&);
    ~ChanticleerEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    bool keyPressed (const juce::KeyPress&) override;
    bool keyStateChanged (bool isKeyDown) override;
    void parentHierarchyChanged() override;

private:
    class TapPad;

    void updateClickButton();
    void toggleFullScreen();

    ChanticleerProcessor& processor;
    juce::TextButton clickButton, fullScreenButton;
    std::array<std::unique_ptr<TapPad>, 16> pads;
    std::array<bool, 16> keyHeld {};
    juce::Rectangle<int> laterArea;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ChanticleerEditor)
};
