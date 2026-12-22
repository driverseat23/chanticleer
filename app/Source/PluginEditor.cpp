#include "PluginEditor.h"
#include "PluginProcessor.h"

#include "chanticleer/PadLayout.h"

#include <algorithm>
#include <functional>
#include <vector>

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
// The step grid (S1, S2): one row per pad the kit has a sound for, 16 steps.
// Tap a step: off, on, accent, off. Drag up or down on a lit step to set its
// velocity. Tap a row's name to hear the pad.
class ChanticleerEditor::StepGrid final : public juce::Component, private juce::Timer
{
public:
    explicit StepGrid (ChanticleerProcessor& p) : processor (p)
    {
        if (const auto* kit = processor.getKit())
            for (size_t s = 0; s < chanticleer::padSlots.size(); ++s)
                if (kit->findPad (std::string (chanticleer::padSlots[s].id)) >= 0)
                    rows.push_back (static_cast<int> (s));

        // Bottom row of the pads first (kick, snare...) reads like a drum chart.
        std::stable_sort (rows.begin(), rows.end(), [] (int a, int b) { return a / 4 > b / 4; });

        setWantsKeyboardFocus (false);
        setMouseClickGrabsKeyboardFocus (false);
        startTimerHz (30);
    }

    void paint (juce::Graphics& g) override
    {
        const auto& pattern = processor.getPattern();
        const int playing = processor.getPlayingStep();

        for (size_t r = 0; r < rows.size(); ++r)
        {
            const auto& slot = chanticleer::padSlots[static_cast<size_t> (rows[r])];
            const auto colour = familyColour (slot.family);
            const auto rowBox = rowBounds (static_cast<int> (r));

            g.setColour (colour);
            g.setFont (juce::FontOptions (14.0f, juce::Font::bold));
            g.drawFittedText (juce::String (std::string (slot.displayName)), rowBox.withWidth (labelWidth - 8),
                              juce::Justification::centredLeft, 2);

            for (int s = 0; s < steps; ++s)
            {
                const auto cell = cellBounds (static_cast<int> (r), s).toFloat();
                const auto step = pattern.get (rows[r], s);
                const bool downbeat = s % 4 == 0;

                g.setColour (downbeat ? juce::Colour (0xff2a2f38) : control);
                g.fillRoundedRectangle (cell, 6.0f);

                if (step.isOn())
                {
                    // The bar's height shows the velocity.
                    const float h = cell.getHeight() * (0.25f + 0.75f * step.velocity);
                    g.setColour (colour.withAlpha (step.accent ? 1.0f : 0.75f));
                    g.fillRoundedRectangle (cell.withTop (cell.getBottom() - h), 6.0f);
                    if (step.accent)
                    {
                        g.setColour (text);
                        g.drawRoundedRectangle (cell.reduced (1.0f), 6.0f, 2.0f);
                        g.setColour (background);
                        g.setFont (juce::FontOptions (12.0f, juce::Font::bold));
                        g.drawText (">", cell.withHeight (18.0f), juce::Justification::centred);
                    }
                }

                if (s == playing)
                {
                    g.setColour (text.withAlpha (0.9f));
                    g.drawRoundedRectangle (cell.expanded (1.5f), 7.0f, 2.0f);
                }
            }
        }

        // Beat numbers under the grid: 1, 2, 3, 4.
        if (! rows.empty())
        {
            g.setColour (mutedText);
            g.setFont (juce::FontOptions (12.0f));
            for (int s = 0; s < steps; s += 4)
                g.drawText (juce::String (s / 4 + 1),
                            cellBounds (static_cast<int> (rows.size()) - 1, s).translated (0, rowHeight()).withHeight (16),
                            juce::Justification::centred);
        }
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        dragRow = dragStep = -1;
        dragged = false;
        const auto pos = e.getPosition();
        for (size_t r = 0; r < rows.size(); ++r)
        {
            if (! rowBounds (static_cast<int> (r)).contains (pos))
                continue;
            if (pos.x < labelWidth)
            {
                processor.playPad (kitPadFor (rows[r]), 0.85f);
                return;
            }
            for (int s = 0; s < steps; ++s)
                if (cellBounds (static_cast<int> (r), s).expanded (gap / 2 + 3, gap / 2).contains (pos))
                {
                    dragRow = rows[r];
                    dragStep = s;
                    return;
                }
        }
    }

    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (dragRow < 0 || (! dragged && std::abs (e.getDistanceFromDragStartY()) < 8))
            return;
        auto& pattern = processor.getPattern();
        auto step = pattern.get (dragRow, dragStep);
        if (! dragged)
        {
            startVelocity = step.isOn() ? step.velocity : chanticleer::StepPattern::defaultVelocity;
            dragged = true;
        }
        step.velocity = juce::jlimit (0.1f, 1.0f, startVelocity - static_cast<float> (e.getDistanceFromDragStartY()) / 150.0f);
        pattern.set (dragRow, dragStep, step);
        repaint();
    }

    void mouseUp (const juce::MouseEvent&) override
    {
        if (dragRow >= 0 && ! dragged)
        {
            // Tap: off, on, accent, off.
            auto& pattern = processor.getPattern();
            const auto step = pattern.get (dragRow, dragStep);
            if (! step.isOn())
                pattern.set (dragRow, dragStep, { chanticleer::StepPattern::defaultVelocity, false });
            else if (! step.accent)
                pattern.set (dragRow, dragStep, { step.velocity, true });
            else
                pattern.set (dragRow, dragStep, {});
            repaint();
        }
        dragRow = dragStep = -1;
    }

private:
    static constexpr int steps = 16;
    static constexpr int labelWidth = 92;
    static constexpr int gap = 4;

    int kitPadFor (int slot) const
    {
        const auto* kit = processor.getKit();
        return kit != nullptr ? kit->findPad (std::string (chanticleer::padSlots[static_cast<size_t> (slot)].id)) : -1;
    }

    int rowHeight() const
    {
        const int n = juce::jmax (1, static_cast<int> (rows.size()));
        return juce::jlimit (36, 72, (getHeight() - 20) / n);
    }

    juce::Rectangle<int> rowBounds (int r) const { return { 0, r * rowHeight(), getWidth(), rowHeight() }; }

    juce::Rectangle<int> cellBounds (int r, int s) const
    {
        const int beatGap = 6;
        const float cellW = static_cast<float> (getWidth() - labelWidth - 3 * beatGap - (steps - 1) * gap) / steps;
        const int x = labelWidth + static_cast<int> (static_cast<float> (s) * (cellW + gap)) + (s / 4) * beatGap;
        return { x, r * rowHeight() + gap / 2, static_cast<int> (cellW), rowHeight() - gap };
    }

    void timerCallback() override
    {
        const int now = processor.getPlayingStep();
        if (now != lastStep)
        {
            lastStep = now;
            repaint();
        }
    }

    ChanticleerProcessor& processor;
    std::vector<int> rows;
    int dragRow = -1, dragStep = -1, lastStep = -2;
    float startVelocity = 0.0f;
    bool dragged = false;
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

    // Transport (L3, S4): play and stop, tempo, swing.
    styleButton (playButton);
    playButton.setColour (juce::TextButton::buttonOnColourId, juce::Colour (0xffe9c46a));
    playButton.setColour (juce::TextButton::textColourOnId, background);
    playButton.onClick = [this]
    {
        processor.setPlaying (! processor.isPlaying());
        updateTransport();
    };
    addAndMakeVisible (playButton);

    auto nudge = [this] (juce::TextButton& b, const char* label, std::function<void()> action)
    {
        styleButton (b);
        b.setButtonText (label);
        b.onClick = [this, action] { action(); updateTransport(); };
        b.setRepeatSpeed (400, 80); // hold to keep changing
        addAndMakeVisible (b);
    };
    nudge (tempoDown, "-", [this] { processor.setTempo (std::round (processor.getTempo()) - 1.0); });
    nudge (tempoUp, "+", [this] { processor.setTempo (std::round (processor.getTempo()) + 1.0); });
    nudge (swingDown, "-", [this] { processor.setSwing (processor.getSwing() - 0.01); });
    nudge (swingUp, "+", [this] { processor.setSwing (processor.getSwing() + 0.01); });

    // Tap the number to type a value; Enter or tapping elsewhere confirms it.
    auto typeable = [this] (juce::Label& l, std::function<void (double)> apply)
    {
        l.setEditable (true, true, false);
        l.setJustificationType (juce::Justification::centred);
        l.setFont (juce::FontOptions (20.0f, juce::Font::bold));
        l.setColour (juce::Label::textColourId, text);
        l.setColour (juce::Label::outlineColourId, line);
        l.setColour (juce::Label::textWhenEditingColourId, text);
        l.setColour (juce::Label::backgroundWhenEditingColourId, background);
        l.setColour (juce::Label::outlineWhenEditingColourId, juce::Colour (0xffe9c46a));
        l.onEditorShow = [&l]
        {
            if (auto* ed = l.getCurrentTextEditor())
            {
                ed->setInputRestrictions (6, "0123456789.");
                ed->setJustification (juce::Justification::centred);
                ed->setText (l.getText().upToFirstOccurrenceOf ("%", false, false), false);
                ed->selectAll();
            }
        };
        l.onTextChange = [this, &l, apply]
        {
            const auto typed = l.getText().retainCharacters ("0123456789.");
            if (typed.containsAnyOf ("0123456789"))
                apply (typed.getDoubleValue());
            updateTransport();
        };
        // Don't refresh the number here: on Enter, JUCE calls this after taking the
        // typed text but before onTextChange, so a refresh would put the old value back.
        l.onEditorHide = [this]
        {
            juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<ChanticleerEditor> (this)]
            {
                if (safe != nullptr)
                    safe->grabKeyboardFocus();
            });
        };
        addAndMakeVisible (l);
    };
    typeable (tempoValue, [this] (double v) { processor.setTempo (v); });
    typeable (swingValue, [this] (double v) { processor.setSwing (v / 100.0); });

    styleButton (clearButton);
    clearButton.setButtonText ("Clear");
    clearButton.onClick = [this] { processor.getPattern().clear(); stepGrid->repaint(); };
    addAndMakeVisible (clearButton);

    stepGrid = std::make_unique<StepGrid> (processor);
    addAndMakeVisible (*stepGrid);
    updateTransport();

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

void ChanticleerEditor::updateTransport()
{
    const bool on = processor.isPlaying();
    playButton.setButtonText (on ? "Stop" : "Play");
    playButton.setToggleState (on, juce::dontSendNotification);
    if (! tempoValue.isBeingEdited())
        tempoValue.setText (juce::String (processor.getTempo(), 1), juce::dontSendNotification);
    if (! swingValue.isBeingEdited())
        swingValue.setText (juce::String (juce::roundToInt (processor.getSwing() * 100.0)) + "%", juce::dontSendNotification);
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

    if (key == juce::KeyPress::spaceKey)
    {
        playButton.triggerClick();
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

    // Units under the typeable tempo and swing numbers.
    auto unitLabel = [&g] (juce::Rectangle<int> box, const juce::String& unit)
    {
        g.setColour (mutedText);
        g.setFont (juce::FontOptions (11.0f));
        g.drawText (unit, box.withTrimmedTop (box.getHeight() * 2 / 3), juce::Justification::centredTop);
    };
    unitLabel (tempoBox, "BPM");

    // The pattern panel on the right.
    if (! patternPanel.isEmpty())
    {
        g.setColour (panel);
        g.fillRoundedRectangle (patternPanel.toFloat(), 16.0f);
        g.setColour (mutedText);
        g.setFont (juce::FontOptions (13.0f));
        g.drawText ("Tap a step: on, accent, off. Drag up or down: loudness. Space: play",
                    patternPanel.reduced (16, 0).withHeight (48).withTrimmedRight (330), juce::Justification::centredLeft);
        unitLabel (swingBox, "swing");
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

    // Transport, after the title and kit name.
    bar.removeFromLeft (520);
    playButton.setBounds (bar.removeFromLeft (96));
    bar.removeFromLeft (12);
    tempoDown.setBounds (bar.removeFromLeft (48));
    tempoBox = bar.removeFromLeft (84).withY (0).withHeight (72);
    tempoUp.setBounds (bar.removeFromLeft (48));
    tempoValue.setBounds (tempoBox.withTrimmedBottom (tempoBox.getHeight() / 3).withTrimmedTop (10).reduced (4, 0));

    area = area.reduced (24);

    // The grid stays square-ish; the rest of the width is the right column.
    const int gap = 12;
    const int gridSide = juce::jmin (area.getHeight(), area.getWidth() * 38 / 100);
    auto grid = area.removeFromLeft (gridSide);
    area.removeFromLeft (24);
    patternPanel = area;

    auto header = area.reduced (16, 0).removeFromTop (48).withTrimmedTop (6).withTrimmedBottom (2);
    clearButton.setBounds (header.removeFromRight (80));
    header.removeFromRight (16);
    swingUp.setBounds (header.removeFromRight (40));
    swingBox = header.removeFromRight (64).withY (patternPanel.getY()).withHeight (48);
    swingDown.setBounds (header.removeFromRight (40));
    swingValue.setBounds (swingBox.withTrimmedBottom (swingBox.getHeight() / 3).withTrimmedTop (4).reduced (2, 0));
    stepGrid->setBounds (area.reduced (16, 0).withTrimmedTop (56).withTrimmedBottom (12));

    const int cell = (gridSide - 3 * gap) / 4;
    for (int i = 0; i < 16; ++i)
    {
        const int row = i / 4, col = i % 4;
        pads[static_cast<size_t> (i)]->setBounds (grid.getX() + col * (cell + gap), grid.getY() + row * (cell + gap), cell, cell);
    }
}
