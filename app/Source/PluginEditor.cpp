#include "PluginEditor.h"
#include "PluginProcessor.h"

namespace
{
const juce::Colour background (0xff111317);
const juce::Colour panel (0xff1f232a);
const juce::Colour text (0xffeef0f3);

// Drum family colours, the same in every mode (U4).
juce::Colour familyColour (const juce::String& pad)
{
    if (pad.startsWith ("kick") || pad.startsWith ("tom")) return juce::Colour (0xffe8743b);
    if (pad == "snare" || pad == "rim" || pad == "clap")   return juce::Colour (0xff4f8ff7);
    if (pad.startsWith ("hat") || pad == "crash" || pad == "ride") return juce::Colour (0xffe9c46a);
    return juce::Colour (0xff39c0a8);
}

juce::String displayName (const juce::String& pad)
{
    if (pad == "hat-closed") return "Closed hat";
    if (pad == "hat-open") return "Open hat";
    return pad.substring (0, 1).toUpperCase() + pad.substring (1);
}
} // namespace

//==============================================================================
// A pad that sounds on finger-down (U1). Loudness comes from where it is hit:
// higher is louder (U2). Several fingers can hit several pads at once.
class ChanticleerEditor::TapPad final : public juce::Component, private juce::Timer
{
public:
    TapPad (ChanticleerProcessor& p, int index, const juce::String& padName)
        : processor (p), pad (index), name (displayName (padName)), colour (familyColour (padName))
    {
        setTitle (name);
        setAccessible (true);
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        const float fromTop = juce::jlimit (0.0f, 1.0f, e.position.y / static_cast<float> (juce::jmax (1, getHeight())));
        const float velocity = juce::jmap (1.0f - fromTop, 0.35f, 1.0f);
        processor.playPad (pad, velocity);
        flash = 1.0f;
        repaint();
        startTimerHz (60);
    }

    void paint (juce::Graphics& g) override
    {
        const auto r = getLocalBounds().toFloat().reduced (4.0f);
        g.setColour (colour.withAlpha (0.16f + 0.84f * flash));
        g.fillRoundedRectangle (r, 16.0f);
        g.setColour (colour);
        g.drawRoundedRectangle (r, 16.0f, 2.5f);
        g.setColour (flash > 0.5f ? background : text);
        g.setFont (juce::FontOptions (20.0f, juce::Font::bold));
        g.drawFittedText (name, getLocalBounds().reduced (10), juce::Justification::centred, 2);
    }

private:
    void timerCallback() override
    {
        flash *= 0.8f;
        if (flash < 0.02f)
        {
            flash = 0.0f;
            stopTimer();
        }
        repaint();
    }

    ChanticleerProcessor& processor;
    const int pad;
    const juce::String name;
    const juce::Colour colour;
    float flash = 0.0f;
};

//==============================================================================
ChanticleerEditor::ChanticleerEditor (ChanticleerProcessor& p)
    : AudioProcessorEditor (&p), processor (p)
{
    if (const auto* kit = processor.getKit())
        for (size_t i = 0; i < kit->pads.size(); ++i)
        {
            pads.push_back (std::make_unique<TapPad> (processor, static_cast<int> (i), juce::String (kit->pads[i].name)));
            addAndMakeVisible (*pads.back());
        }

    clickButton.onClick = [this]
    {
        processor.setClickRunning (! processor.isClickRunning());
        updateClickButton();
    };
    clickButton.setColour (juce::TextButton::buttonColourId, panel);
    clickButton.setColour (juce::TextButton::buttonOnColourId, juce::Colour (0xffe9c46a));
    clickButton.setColour (juce::TextButton::textColourOnId, background);
    addAndMakeVisible (clickButton);
    updateClickButton();

    setResizable (true, true);
    setResizeLimits (480, 300, 3840, 2160);
    setSize (960, 480);
}

ChanticleerEditor::~ChanticleerEditor() = default;

void ChanticleerEditor::updateClickButton()
{
    const bool running = processor.isClickRunning();
    clickButton.setButtonText (running ? "Metronome on" : "Metronome off");
    clickButton.setToggleState (running, juce::dontSendNotification);
}

void ChanticleerEditor::paint (juce::Graphics& g)
{
    g.fillAll (background);

    auto top = getLocalBounds().removeFromTop (72).reduced (24, 0);
    g.setColour (text);
    g.setFont (juce::FontOptions (24.0f, juce::Font::bold));
    g.drawFittedText ("Chanticleer", top, juce::Justification::centredLeft, 1);

    g.setColour (text.withAlpha (0.65f));
    g.setFont (juce::FontOptions (15.0f));
    const auto* kit = processor.getKit();
    const juce::String status = kit != nullptr
        ? "Kit A3 " + juce::String (kit->name) + " · tap a pad, higher on the pad is louder"
        : "The factory kit could not be loaded";
    g.drawFittedText (status, getLocalBounds().removeFromBottom (44).reduced (24, 0), juce::Justification::centredLeft, 1);
}

void ChanticleerEditor::resized()
{
    auto area = getLocalBounds();
    auto top = area.removeFromTop (72).reduced (24, 12);
    clickButton.setBounds (top.removeFromRight (180));
    area.removeFromBottom (44);
    area = area.reduced (20, 8);

    if (pads.empty())
        return;

    const int w = area.getWidth() / static_cast<int> (pads.size());
    for (auto& pad : pads)
        pad->setBounds (area.removeFromLeft (w));
}
