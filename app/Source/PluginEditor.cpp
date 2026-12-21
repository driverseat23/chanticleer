#include "PluginEditor.h"
#include "PluginProcessor.h"

ChanticleerEditor::ChanticleerEditor (ChanticleerProcessor& p)
    : AudioProcessorEditor (&p), processor (p)
{
    // Touch-first (U1): the button reacts on a tap and needs no hovering.
    clickButton.onClick = [this]
    {
        processor.setClickRunning (! processor.isClickRunning());
        updateButton();
    };

    clickButton.setColour (juce::TextButton::buttonColourId, juce::Colour (0xff2b2f36));
    clickButton.setColour (juce::TextButton::buttonOnColourId, juce::Colour (0xffd9822b));
    addAndMakeVisible (clickButton);
    updateButton();

    setResizable (true, true);
    setResizeLimits (360, 260, 2400, 1600);
    setSize (640, 400);
}

void ChanticleerEditor::updateButton()
{
    const bool running = processor.isClickRunning();
    clickButton.setButtonText (running ? "Stop click" : "Start click");
    clickButton.setToggleState (running, juce::dontSendNotification);
}

void ChanticleerEditor::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colour (0xff15171b));

    g.setColour (juce::Colours::white);
    g.setFont (juce::FontOptions (40.0f, juce::Font::bold));
    g.drawFittedText ("Chanticleer", getLocalBounds().removeFromTop (getHeight() / 3), juce::Justification::centred, 1);

    g.setColour (juce::Colours::white.withAlpha (0.6f));
    g.setFont (juce::FontOptions (18.0f));
    g.drawFittedText ("Phase 0 build skeleton: a click on every beat at 120 BPM",
                      getLocalBounds().removeFromBottom (60), juce::Justification::centred, 2);
}

void ChanticleerEditor::resized()
{
    auto area = getLocalBounds().reduced (40);
    area.removeFromTop (getHeight() / 3 - 40);
    area.removeFromBottom (40);
    clickButton.setBounds (area.withSizeKeepingCentre (juce::jmin (area.getWidth(), 360), juce::jmin (area.getHeight(), 140)));
}
