#include "PluginEditor.h"
#include "PluginProcessor.h"

#include "chanticleer/PadLayout.h"

using chanticleer::DrumFamily;

namespace
{
const juce::Colour background (0xff111317);
const juce::Colour topBar (0xff171a1f);
const juce::Colour panel (0xff1b1e24);
const juce::Colour control (0xff1f232a);
const juce::Colour line (0xff2a2f38);
const juce::Colour text (0xffeef0f3);
const juce::Colour mutedText (0xffa4adba);

// Drum family colours, the same in every mode (U4).
juce::Colour familyColour (DrumFamily f)
{
    switch (f)
    {
        case DrumFamily::kicksAndToms:   return juce::Colour (0xffe8743b);
        case DrumFamily::snaresAndClaps: return juce::Colour (0xff4f8ff7);
        case DrumFamily::hatsAndCymbals: return juce::Colour (0xffe9c46a);
        case DrumFamily::percussion:     return juce::Colour (0xff39c0a8);
    }
    return text;
}

// The family icon from the sketch, drawn in a 40 x 40 box, so colour is never the only cue.
juce::Path familyIcon (DrumFamily f)
{
    juce::Path p;
    switch (f)
    {
        case DrumFamily::kicksAndToms:
            p.addEllipse (5.0f, 5.0f, 30.0f, 30.0f);
            p.addEllipse (14.0f, 14.0f, 12.0f, 12.0f);
            break;
        case DrumFamily::snaresAndClaps:
            p.addEllipse (6.0f, 8.0f, 28.0f, 10.0f);
            p.startNewSubPath (6.0f, 13.0f);
            p.lineTo (6.0f, 26.0f);
            p.quadraticTo (20.0f, 36.0f, 34.0f, 26.0f);
            p.lineTo (34.0f, 13.0f);
            break;
        case DrumFamily::hatsAndCymbals:
            p.startNewSubPath (4.0f, 18.0f);
            p.quadraticTo (20.0f, 9.0f, 36.0f, 18.0f);
            p.startNewSubPath (20.0f, 12.0f);
            p.lineTo (20.0f, 36.0f);
            break;
        case DrumFamily::percussion:
            p.addRoundedRectangle (13.0f, 6.0f, 14.0f, 22.0f, 7.0f);
            p.startNewSubPath (20.0f, 28.0f);
            p.lineTo (20.0f, 36.0f);
            break;
    }
    return p;
}

void styleButton (juce::TextButton& b)
{
    b.setColour (juce::TextButton::buttonColourId, control);
    b.setColour (juce::TextButton::textColourOffId, text);
    b.setWantsKeyboardFocus (false);
    b.setMouseClickGrabsKeyboardFocus (false);
}
} // namespace

//==============================================================================
// One pad. It sounds on finger-down (U1); each finger is its own mouse source,
// so several pads can be hit at once. Higher on the pad is louder (U2).
class ChanticleerEditor::TapPad final : public juce::Component, private juce::Timer
{
public:
    TapPad (ChanticleerProcessor& p, const chanticleer::PadSlot& s, int kitIndex)
        : processor (p), slot (s), kitPad (kitIndex), colour (familyColour (s.family)), icon (familyIcon (s.family))
    {
        setTitle (juce::String (std::string (slot.displayName)));
        setDescription (kitPad >= 0 ? "Drum pad" : "Empty pad: this kit has no sound here");
        setWantsKeyboardFocus (false);
        setMouseClickGrabsKeyboardFocus (false);
    }

    bool hasSound() const noexcept { return kitPad >= 0; }

    void hit (float velocity)
    {
        if (! hasSound())
            return;
        processor.playPad (kitPad, velocity);
        flash = 1.0f;
        repaint();
        startTimerHz (60);
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        const float fromTop = juce::jlimit (0.0f, 1.0f, e.position.y / static_cast<float> (juce::jmax (1, getHeight())));
        hit (juce::jmap (1.0f - fromTop, 0.3f, 1.0f));
    }

    void paint (juce::Graphics& g) override
    {
        const auto r = getLocalBounds().toFloat().reduced (1.5f);
        const float alpha = hasSound() ? 1.0f : 0.35f;

        g.setColour (flash > 0.0f ? colour.withAlpha (0.16f + 0.84f * flash) : colour.withAlpha (0.16f * alpha));
        g.fillRoundedRectangle (r, 16.0f);
        g.setColour (colour.withAlpha (alpha));
        g.drawRoundedRectangle (r, 16.0f, 2.0f);

        const auto fg = flash > 0.5f ? background : text.withAlpha (hasSound() ? 1.0f : 0.4f);
        g.setColour (fg);

        // Icon above the name, as in the sketch.
        const float iconSize = juce::jlimit (24.0f, 48.0f, r.getHeight() * 0.28f);
        const float total = iconSize + 10.0f + 20.0f;
        const float top = r.getCentreY() - total / 2.0f;
        const auto iconBox = juce::Rectangle<float> (iconSize, iconSize).withCentre ({ r.getCentreX(), top + iconSize / 2.0f });
        g.strokePath (icon, juce::PathStrokeType (3.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded),
                      juce::AffineTransform::scale (iconSize / 40.0f).translated (iconBox.getX(), iconBox.getY()));

        g.setFont (juce::FontOptions (16.0f, juce::Font::bold));
        g.drawFittedText (juce::String (std::string (slot.displayName)),
                          juce::Rectangle<int> (static_cast<int> (r.getX()) + 4, static_cast<int> (top + iconSize + 10.0f),
                                                static_cast<int> (r.getWidth()) - 8, 20),
                          juce::Justification::centred, 1);

        g.setFont (juce::FontOptions (12.0f, juce::Font::bold));
        g.setColour (fg.withMultipliedAlpha (0.75f));
        g.drawText (juce::String::charToString (slot.key), getLocalBounds().reduced (10, 8), juce::Justification::topRight);
    }

private:
    void timerCallback() override
    {
        flash *= 0.75f;
        if (flash < 0.03f)
        {
            flash = 0.0f;
            stopTimer();
        }
        repaint();
    }

    ChanticleerProcessor& processor;
    const chanticleer::PadSlot& slot;
    const int kitPad;
    const juce::Colour colour;
    const juce::Path icon;
    float flash = 0.0f;
};

//==============================================================================
ChanticleerEditor::ChanticleerEditor (ChanticleerProcessor& p)
    : AudioProcessorEditor (&p), processor (p)
{
    const auto* kit = processor.getKit();
    for (size_t i = 0; i < chanticleer::padSlots.size(); ++i)
    {
        const auto& slot = chanticleer::padSlots[i];
        const int kitIndex = kit != nullptr ? kit->findPad (std::string (slot.id)) : -1;
        pads[i] = std::make_unique<TapPad> (processor, slot, kitIndex);
        addAndMakeVisible (*pads[i]);
    }

    styleButton (clickButton);
    clickButton.setColour (juce::TextButton::buttonOnColourId, juce::Colour (0xffe9c46a));
    clickButton.setColour (juce::TextButton::textColourOnId, background);
    clickButton.onClick = [this]
    {
        processor.setClickRunning (! processor.isClickRunning());
        updateClickButton();
    };
    addAndMakeVisible (clickButton);
    updateClickButton();

    // Full screen for the stage (L1, U3): only the standalone app owns its window.
    if (processor.wrapperType == juce::AudioProcessor::wrapperType_Standalone)
    {
        styleButton (fullScreenButton);
        fullScreenButton.setButtonText ("Full screen");
        fullScreenButton.onClick = [this] { toggleFullScreen(); };
        addAndMakeVisible (fullScreenButton);
    }

    setWantsKeyboardFocus (true);
    setResizable (true, true);
    setResizeLimits (800, 450, 3840, 2160);

    // Open at the sketch's size, or smaller so it fits a scaled laptop screen.
    int width = 1366, height = 728;
    if (const auto* display = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay())
    {
        const auto area = display->userBounds.toNearestInt();
        width = juce::jlimit (800, 1366, area.getWidth() - 40);
        height = juce::jlimit (450, 728, area.getHeight() - 80);
    }
    setSize (width, height);
}

ChanticleerEditor::~ChanticleerEditor()
{
    auto& desktop = juce::Desktop::getInstance();
    if (desktop.getKioskModeComponent() == getTopLevelComponent())
        desktop.setKioskModeComponent (nullptr);
}

void ChanticleerEditor::parentHierarchyChanged()
{
    if (isShowing())
        grabKeyboardFocus();
}

void ChanticleerEditor::updateClickButton()
{
    const bool running = processor.isClickRunning();
    clickButton.setButtonText (running ? "Metronome on" : "Metronome off");
    clickButton.setToggleState (running, juce::dontSendNotification);
}

void ChanticleerEditor::toggleFullScreen()
{
    auto& desktop = juce::Desktop::getInstance();
    auto* window = getTopLevelComponent();
    const bool isFull = desktop.getKioskModeComponent() == window;
    desktop.setKioskModeComponent (isFull ? nullptr : window, false);
    fullScreenButton.setButtonText (isFull ? "Full screen" : "Exit full screen");
    grabKeyboardFocus();
}

bool ChanticleerEditor::keyPressed (const juce::KeyPress& key)
{
    if (key == juce::KeyPress::F11Key && fullScreenButton.isVisible())
    {
        toggleFullScreen();
        return true;
    }
    if (key == juce::KeyPress::escapeKey && juce::Desktop::getInstance().getKioskModeComponent() == getTopLevelComponent())
    {
        toggleFullScreen();
        return true;
    }

    const auto c = juce::CharacterFunctions::toUpperCase (key.getTextCharacter());
    for (size_t i = 0; i < chanticleer::padSlots.size(); ++i)
    {
        if (c != static_cast<juce::juce_wchar> (chanticleer::padSlots[i].key))
            continue;
        if (! keyHeld[i]) // holding a key down does not repeat the hit
        {
            keyHeld[i] = true;
            pads[i]->hit (key.getModifiers().isShiftDown() ? 1.0f : 0.8f);
        }
        return true;
    }
    return false;
}

bool ChanticleerEditor::keyStateChanged (bool)
{
    for (size_t i = 0; i < chanticleer::padSlots.size(); ++i)
        if (keyHeld[i] && ! juce::KeyPress::isKeyCurrentlyDown (static_cast<int> (chanticleer::padSlots[i].key)))
            keyHeld[i] = false;
    return false;
}

void ChanticleerEditor::paint (juce::Graphics& g)
{
    g.fillAll (background);

    // Top bar
    auto bar = getLocalBounds().removeFromTop (72);
    g.setColour (topBar);
    g.fillRect (bar);
    g.setColour (line);
    g.fillRect (bar.removeFromBottom (1));

    bar = bar.reduced (24, 0);
    g.setColour (text);
    g.setFont (juce::FontOptions (22.0f, juce::Font::bold));
    g.drawText ("Chanticleer", bar.removeFromLeft (160), juce::Justification::centredLeft);

    const auto* kit = processor.getKit();
    g.setFont (juce::FontOptions (15.0f));
    g.setColour (mutedText);
    g.drawText (kit != nullptr ? "Kit  " : "", bar.removeFromLeft (36), juce::Justification::centredLeft);
    g.setColour (kit != nullptr ? text : juce::Colour (0xffff5b5b));
    g.setFont (juce::FontOptions (15.0f, juce::Font::bold));
    g.drawText (kit != nullptr ? "A3 " + juce::String (kit->name) : "The factory kit could not be loaded",
                bar.removeFromLeft (320), juce::Justification::centredLeft);

    // Where the step 5 controls will go.
    if (! laterArea.isEmpty())
    {
        g.setColour (panel);
        g.fillRoundedRectangle (laterArea.toFloat(), 16.0f);
        g.setColour (mutedText);
        g.setFont (juce::FontOptions (15.0f));
        g.drawFittedText ("Tap the pads, or use the keys shown on them.\nHigher on a pad is louder; Shift with a key is louder.\n\n"
                          "Sections, the effects pad and mutes come here in a later step.",
                          laterArea.reduced (24), juce::Justification::centred, 6);
    }
}

void ChanticleerEditor::resized()
{
    auto area = getLocalBounds();
    auto bar = area.removeFromTop (72).reduced (24, 12);
    if (fullScreenButton.isVisible())
    {
        fullScreenButton.setBounds (bar.removeFromRight (150));
        bar.removeFromRight (12);
    }
    clickButton.setBounds (bar.removeFromRight (160));

    area = area.reduced (24);

    // The grid stays square-ish; the rest of the width is the right column.
    const int gap = 12;
    const int gridSide = juce::jmin (area.getHeight(), area.getWidth() * 6 / 10);
    auto grid = area.removeFromLeft (gridSide);
    area.removeFromLeft (24);
    laterArea = area.getWidth() > 120 ? area : juce::Rectangle<int>();

    const int cell = (gridSide - 3 * gap) / 4;
    for (int i = 0; i < 16; ++i)
    {
        const int row = i / 4, col = i % 4;
        pads[static_cast<size_t> (i)]->setBounds (grid.getX() + col * (cell + gap), grid.getY() + row * (cell + gap), cell, cell);
    }
}
