#include "PluginEditor.h"
#include "PluginProcessor.h"

#include <algorithm>
#include <functional>
#include <vector>

using chanticleer::DrumFamily;
using chanticleer::PatternBank;
using C = design::Colour;

namespace
{
constexpr const char* sectionNames[PatternBank::numSections] = { "Intro", "Verse", "Chorus", "Bridge", "Outro" };
constexpr const char* muteNames[chanticleer::numDrumFamilies] = { "Kick", "Snare", "Hats", "Perc" };

// The design system's instrument colours, the same in both themes and in Henhouse.
C instrumentColour (DrumFamily f)
{
    switch (f)
    {
        case DrumFamily::kick:       return C::inst_kick;
        case DrumFamily::snare:      return C::inst_snare;
        case DrumFamily::cymbal:     return C::inst_cymbal;
        case DrumFamily::percussion: return C::inst_perc;
    }
    return C::inst_fx;
}

void keyOnly (juce::Component& c)
{
    // Keys never take the keyboard focus, so Space and the pad keys keep working.
    c.setWantsKeyboardFocus (false);
    c.setMouseClickGrabsKeyboardFocus (false);
}

juce::String upper (std::string_view s) { return juce::String (std::string (s)).toUpperCase(); }

// Short pad labels that fit a pad at any window size, as in the design mockup.
juce::String padLabel (const chanticleer::PadSlot& slot)
{
    const juce::String id (std::string (slot.id));
    if (id == "hat-closed") return "CL HAT";
    if (id == "hat-open")   return "OP HAT";
    if (id == "hat-pedal")  return "PD HAT";
    if (id == "tambourine") return "TAMB";
    if (id == "tom-floor")  return "FL TOM";
    return upper (slot.displayName);
}

// A recessed area: fill plus the well-inset shadow along its top edge.
void drawWell (juce::Graphics& g, const Theme& theme, juce::Rectangle<float> r, juce::Colour fill, float radius)
{
    g.setColour (fill);
    g.fillRoundedRectangle (r, radius);
    juce::Graphics::ScopedSaveState s (g);
    g.reduceClipRegion (r.withHeight (2.0f).toNearestInt());
    g.setColour (theme.wellShade());
    g.fillRoundedRectangle (r, radius);
}

// A display: bezel frame, lcd fill, recessed.
void drawLcd (juce::Graphics& g, const Theme& theme, juce::Rectangle<float> r)
{
    g.setColour (theme (C::bezel));
    g.fillRoundedRectangle (r, static_cast<float> (design::radius_sm));
    drawWell (g, theme, r.reduced (2.0f), theme (C::lcd), static_cast<float> (design::radius_sm) - 1.0f);
}

void drawPanel (juce::Graphics& g, const Theme& theme, juce::Rectangle<int> r, const juce::String& title)
{
    g.setColour (theme (C::panel));
    g.fillRoundedRectangle (r.toFloat(), static_cast<float> (design::radius_lg));
    g.setColour (theme (C::line));
    g.drawRoundedRectangle (r.toFloat().reduced (0.5f), static_cast<float> (design::radius_lg), 1.0f);
    g.setColour (theme (C::ink_muted));
    g.setFont (Theme::silkscreen());
    g.drawText (title.toUpperCase(), r.reduced (design::space_4, 0).withTop (r.getY() + 12).withHeight (16),
                juce::Justification::centredLeft);
}

constexpr int panelTitle = 36; // room for a panel's silkscreened title
} // namespace

//==============================================================================
// A key that acts while held (HOLD FILL), unlike a TextButton which acts on release.
class ChanticleerEditor::HoldKey final : public juce::TextButton
{
public:
    std::function<void (bool)> onHold;

    void mouseDown (const juce::MouseEvent& e) override
    {
        juce::TextButton::mouseDown (e);
        if (onHold)
            onHold (true);
    }

    void mouseUp (const juce::MouseEvent& e) override
    {
        juce::TextButton::mouseUp (e);
        if (onHold)
            onHold (false);
    }
};

//==============================================================================
// One pad (Pad.md). It sounds on finger-down (U1); each finger is its own mouse
// source, so several pads can be hit at once. Higher on the pad is louder (U2).
class ChanticleerEditor::TapPad final : public juce::Component, private juce::Timer
{
public:
    TapPad (ChanticleerProcessor& p, const Theme& t, const chanticleer::PadSlot& s, int kitIndex)
        : processor (p), theme (t), slot (s), kitPad (kitIndex)
    {
        setTitle (juce::String (std::string (slot.displayName)));
        setDescription (kitPad >= 0 ? "Drum pad" : "Empty pad: this kit has no sound here");
        keyOnly (*this);
    }

    bool hasSound() const noexcept { return kitPad >= 0; }

    void hit (float velocity)
    {
        if (! hasSound())
            return;
        processor.playPad (kitPad, velocity);
        lit = 6; // frames at 30 Hz
        repaint();
        startTimerHz (30);
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        const float fromTop = juce::jlimit (0.0f, 1.0f, e.position.y / static_cast<float> (juce::jmax (1, getHeight())));
        hit (juce::jmap (1.0f - fromTop, 0.3f, 1.0f));
    }

    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat().reduced (2.0f);
        const float radius = static_cast<float> (design::radius_md);
        const float alpha = hasSound() ? 1.0f : 0.4f;

        g.setColour (theme (instrumentColour (slot.family)).withMultipliedAlpha (alpha));
        g.fillRoundedRectangle (r, radius);
        {
            juce::Graphics::ScopedSaveState s (g);
            g.reduceClipRegion (r.withTop (r.getBottom() - 5.0f).toNearestInt());
            g.setColour (theme.capShade (true).withMultipliedAlpha (alpha));
            g.fillRoundedRectangle (r, radius);
        }
        g.setColour (theme (C::clip_edge).withMultipliedAlpha (alpha));
        g.drawRoundedRectangle (r, radius, 1.0f);

        // The pad that is playing: a 3 px ink ring and a white LED.
        if (lit > 0)
        {
            g.setColour (theme (C::ink));
            g.drawRoundedRectangle (r.expanded (0.5f), radius + 1.0f, 3.0f);
        }

        const auto inner = r.reduced (10.0f, 8.0f).withTrimmedBottom (5.0f);
        g.setColour (theme (C::on_key).withMultipliedAlpha (alpha));
        g.setFont (Theme::label (15.0f, true));
        g.drawFittedText (padLabel (slot), inner.withTrimmedRight (30.0f).toNearestInt(),
                          juce::Justification::bottomLeft, 2, 0.85f);

        // The computer key for this pad (U5), next to the LED.
        g.setColour (theme (C::on_key).withMultipliedAlpha (0.6f * alpha));
        g.setFont (Theme::label (12.0f));
        g.drawText (juce::String::charToString (slot.key), inner.withTrimmedRight (13.0f).withTop (inner.getBottom() - 16.0f).toNearestInt(),
                    juce::Justification::bottomRight);

        const auto led = juce::Rectangle<float> (8.0f, 8.0f).withPosition (inner.getRight() - 8.0f, inner.getBottom() - 10.0f);
        g.setColour (lit > 0 ? juce::Colours::white : theme (C::on_key).withAlpha (0.25f * alpha));
        g.fillEllipse (led);
    }

private:
    void timerCallback() override
    {
        if (--lit <= 0)
        {
            lit = 0;
            stopTimer();
        }
        repaint();
    }

    ChanticleerProcessor& processor;
    const Theme& theme;
    const chanticleer::PadSlot& slot;
    const int kitPad;
    int lit = 0;
};

//==============================================================================
// The step rows (StepRow.md, S1, S2): one row per pad the kit has a sound for,
// 16 steps, for the section shown. Tap a step: off, on, accent, off. Drag up or
// down to set its loudness. Tap a row's pad key to hear the pad. When the kit has
// more pads than fit, a key above the pad names turns to the next group of rows.
class ChanticleerEditor::StepGrid final : public juce::Component, private juce::Timer
{
public:
    StepGrid (ChanticleerProcessor& p, const Theme& t) : processor (p), theme (t)
    {
        if (const auto* kit = processor.getKit())
            for (size_t s = 0; s < chanticleer::padSlots.size(); ++s)
                if (kit->findPad (std::string (chanticleer::padSlots[s].id)) >= 0)
                    rows.push_back (static_cast<int> (s));

        // Bottom row of the pads first (kick, snare...) reads like a drum chart.
        std::stable_sort (rows.begin(), rows.end(), [] (int a, int b) { return a / 4 > b / 4; });

        keyOnly (*this);
        startTimerHz (30);
    }

    void paint (juce::Graphics& g) override
    {
        const auto& pattern = processor.getPattern();
        const int playing = processor.getPlayingStep();
        const float radius = static_cast<float> (design::radius_md);

        // LEDs above the columns: the step playing now.
        for (int s = 0; s < steps; ++s)
        {
            const auto cell = cellBounds (0, s).toFloat();
            const auto led = juce::Rectangle<float> (8.0f, 8.0f).withCentre ({ cell.getCentreX(), static_cast<float> (ledRow()) - 8.0f });
            g.setColour (s == playing ? theme (C::accent) : theme (C::led_off));
            g.fillEllipse (led);
            if (s == playing)
            {
                g.setColour (theme (C::accent).withAlpha (0.3f));
                g.drawEllipse (led.expanded (1.0f), 2.0f);
            }
        }

        if (pageCount() > 1)
        {
            const auto pager = pagerBounds().toFloat();
            g.setColour (theme (C::key));
            g.fillRoundedRectangle (pager, radius);
            drawCap (g, pager, radius);
            g.setColour (theme (C::edge));
            g.drawRoundedRectangle (pager, radius, 1.0f);
            g.setColour (theme (C::ink));
            g.setFont (Theme::label (14.0f, true));
            g.drawFittedText ("PADS " + juce::String (currentPage() + 1) + "/" + juce::String (pageCount()),
                              pager.reduced (8.0f, 0.0f).withTrimmedBottom (3.0f).toNearestInt(), juce::Justification::centred, 1, 0.8f);
        }

        for (int row = 0; row < rowsShown(); ++row)
        {
            const int padSlot = slotAt (row);
            const auto& slot = chanticleer::padSlots[static_cast<size_t> (padSlot)];

            // The pad key on the left, in its instrument colour.
            const auto padKey = padKeyBounds (row).toFloat();
            g.setColour (theme (instrumentColour (slot.family)));
            g.fillRoundedRectangle (padKey, radius);
            drawCap (g, padKey, radius);
            g.setColour (theme (C::clip_edge));
            g.drawRoundedRectangle (padKey, radius, 1.0f);
            g.setColour (theme (C::on_key));
            g.setFont (Theme::label (14.0f, true));
            g.drawFittedText (upper (slot.displayName), padKey.reduced (8.0f, 0.0f).withTrimmedBottom (3.0f).toNearestInt(),
                              juce::Justification::centred, 1, 0.8f);

            for (int s = 0; s < steps; ++s)
            {
                const auto cell = cellBounds (row, s).toFloat();
                const auto step = pattern.get (padSlot, s);

                // Groups of 4 steps alternate key and panel, so the beats read at a glance.
                g.setColour (theme ((s / 4) % 2 == 0 ? C::key : C::panel));
                g.fillRoundedRectangle (cell, radius);

                if (step.isOn())
                {
                    // An active step is yolk; its height shows the loudness.
                    const float h = cell.getHeight() * (0.3f + 0.7f * step.velocity);
                    juce::Graphics::ScopedSaveState s2 (g);
                    g.reduceClipRegion (cell.withTop (cell.getBottom() - h).toNearestInt());
                    g.setColour (theme (C::accent));
                    g.fillRoundedRectangle (cell, radius);
                }
                drawCap (g, cell, radius);
                g.setColour (theme (step.isOn() ? C::clip_edge : C::edge));
                g.drawRoundedRectangle (cell, radius, 1.0f);

                if (step.accent)
                {
                    // Accent: a solid triangle at the top of the key.
                    juce::Path tri;
                    const float cx = cell.getCentreX(), top = cell.getY() + 5.0f;
                    tri.addTriangle (cx - 5.0f, top, cx + 5.0f, top, cx, top + 6.0f);
                    g.setColour (theme (C::on_key));
                    g.fillPath (tri);
                }

                // Played early or late (S2): a mark left or right of the middle.
                if (step.isOn() && std::abs (step.nudge) >= 0.02f)
                {
                    g.setColour (theme (C::on_key));
                    g.fillRect (juce::Rectangle<float> (3.0f, 8.0f).withCentre ({ cell.getCentreX() + step.nudge * (cell.getWidth() - 10.0f), cell.getBottom() - 11.0f }));
                }

                if (s == playing)
                {
                    g.setColour (theme (C::ink));
                    g.drawRoundedRectangle (cell.expanded (1.5f), radius + 1.0f, 2.0f);
                }
            }
        }
    }

    // Each finger has its own press, and keeps the pattern it landed on even if the
    // section changes before it lifts.
    struct Press
    {
        chanticleer::StepPattern* pattern = nullptr;
        int row = -1, step = -1;
        float startVelocity = 0.0f;
        bool dragged = false;
    };

    Press& pressFor (const juce::MouseEvent& e)
    {
        return presses[static_cast<size_t> (e.source.getIndex()) % presses.size()];
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        auto& press = pressFor (e);
        press = {};
        const auto pos = e.getPosition();
        if (pageCount() > 1 && pagerBounds().expanded (gap, gap / 2).contains (pos))
        {
            page = (currentPage() + 1) % pageCount();
            repaint();
            return;
        }
        for (int row = 0; row < rowsShown(); ++row)
        {
            if (padKeyBounds (row).contains (pos))
            {
                processor.playPad (kitPadFor (slotAt (row)), 0.85f);
                return;
            }
            for (int s = 0; s < steps; ++s)
                if (cellBounds (row, s).expanded (gap / 2 + 2, gap / 2).contains (pos))
                {
                    press.pattern = &processor.getPattern();
                    press.row = slotAt (row);
                    press.step = s;
                    return;
                }
        }
    }

    void mouseDrag (const juce::MouseEvent& e) override
    {
        auto& press = pressFor (e);
        if (press.pattern == nullptr || (! press.dragged && std::abs (e.getDistanceFromDragStartY()) < 8))
            return;
        auto step = press.pattern->get (press.row, press.step);
        if (! press.dragged)
        {
            press.startVelocity = step.isOn() ? step.velocity : chanticleer::StepPattern::defaultVelocity;
            press.dragged = true;
        }
        step.velocity = juce::jlimit (0.1f, 1.0f, press.startVelocity - static_cast<float> (e.getDistanceFromDragStartY()) / 150.0f);
        press.pattern->set (press.row, press.step, step);
        repaint();
    }

    void mouseUp (const juce::MouseEvent& e) override
    {
        auto& press = pressFor (e);
        if (press.pattern != nullptr && ! press.dragged)
        {
            // Tap: off, on, accent, off.
            auto& pattern = *press.pattern;
            const auto step = pattern.get (press.row, press.step);
            if (! step.isOn())
                pattern.set (press.row, press.step, { chanticleer::StepPattern::defaultVelocity, false });
            else if (! step.accent)
                pattern.set (press.row, press.step, { step.velocity, true, step.nudge });
            else
                pattern.set (press.row, press.step, {});
            repaint();
        }
        if (press.pattern != nullptr)
            processor.commitEdit();
        press = {};
    }

private:
    static constexpr int steps = 16;
    static constexpr int padKeyWidth = 112;
    static constexpr int gap = 4;
    static constexpr int goodRowHeight = 28; // for fingers
    static constexpr int minRowHeight = 20;  // only in the smallest windows
    static constexpr int pagerHeight = 32;
    static constexpr int ledRowHeight = 16;

    void drawCap (juce::Graphics& g, juce::Rectangle<float> r, float radius) const
    {
        juce::Graphics::ScopedSaveState s (g);
        g.reduceClipRegion (r.withTop (r.getBottom() - 4.0f).toNearestInt());
        g.setColour (theme.capShade (false));
        g.fillRoundedRectangle (r, radius);
    }

    int kitPadFor (int slot) const
    {
        const auto* kit = processor.getKit();
        return kit != nullptr ? kit->findPad (std::string (chanticleer::padSlots[static_cast<size_t> (slot)].id)) : -1;
    }

    // Pages of rows: one when every pad fits, more when the rows would get too thin.
    int rowsPerPage() const
    {
        const int all = juce::jmax (1, static_cast<int> (rows.size()));
        if (getHeight() - ledRowHeight >= all * (all <= 5 ? minRowHeight : goodRowHeight))
            return all;
        // Rows a finger can hit, unless that leaves fewer than five on a page.
        const int space = getHeight() - pagerHeight - gap / 2;
        const int fit = juce::jmax (space / goodRowHeight, juce::jmin (5, space / minRowHeight));
        return juce::jlimit (1, all, fit);
    }

    int pageCount() const
    {
        const int perPage = rowsPerPage();
        return juce::jmax (1, (static_cast<int> (rows.size()) + perPage - 1) / perPage);
    }

    int currentPage() const { return juce::jmin (page, pageCount() - 1); } // the window may have grown
    int rowsShown() const { return juce::jmin (rowsPerPage(), static_cast<int> (rows.size()) - currentPage() * rowsPerPage()); }
    int slotAt (int row) const { return rows[static_cast<size_t> (currentPage() * rowsPerPage() + row)]; }

    int ledRow() const { return pageCount() > 1 ? pagerHeight + gap / 2 : ledRowHeight; }
    juce::Rectangle<int> pagerBounds() const { return { 0, 0, padKeyWidth, pagerHeight - gap / 2 }; }

    int rowHeight() const
    {
        return juce::jlimit (minRowHeight, design::touch_min + 12, (getHeight() - ledRow()) / rowsPerPage());
    }

    juce::Rectangle<int> padKeyBounds (int r) const
    {
        return { 0, ledRow() + r * rowHeight() + gap / 2, padKeyWidth, rowHeight() - gap };
    }

    juce::Rectangle<int> cellBounds (int r, int s) const
    {
        const int groupGap = 10;
        const int left = padKeyWidth + design::space_3;
        const float cellW = static_cast<float> (getWidth() - left - 3 * groupGap - (steps - 1) * gap) / steps;
        const int x = left + static_cast<int> (static_cast<float> (s) * (cellW + gap)) + (s / 4) * groupGap;
        return { x, ledRow() + r * rowHeight() + gap / 2, static_cast<int> (cellW), rowHeight() - gap };
    }

    void timerCallback() override
    {
        const int now = processor.getPlayingStep();
        const auto* shown = &processor.getPattern();
        if (now != lastStep || shown != lastPattern)
        {
            lastStep = now;
            lastPattern = shown;
            repaint();
        }
    }

    ChanticleerProcessor& processor;
    const Theme& theme;
    std::vector<int> rows;
    std::array<Press, 16> presses {};
    int page = 0;
    int lastStep = -2;
    const chanticleer::StepPattern* lastPattern = nullptr;
};

//==============================================================================
// The effects pad (L4): one finger adds space (reverb) upward and grit (bit-crush
// and tape) to the right. Lifting the finger returns to the dry sound, unless
// LATCH is on: then the effect stays where the finger left it.
class ChanticleerEditor::EffectsPad final : public juce::Component
{
public:
    EffectsPad (ChanticleerProcessor& p, const Theme& t) : processor (p), theme (t)
    {
        setTitle ("Effects pad");
        setDescription ("Drag up for space, right for grit. Let go for the dry sound, or turn on Latch to keep it.");
        keyOnly (*this);
    }

    void paint (juce::Graphics& g) override
    {
        const auto r = getLocalBounds().toFloat();
        drawWell (g, theme, r, theme (C::well), static_cast<float> (design::radius_md));
        g.setColour (theme (C::edge));
        g.drawRoundedRectangle (r.reduced (0.5f), static_cast<float> (design::radius_md), 1.0f);

        // Quarter lines, like the grid of the steps.
        g.setColour (theme (C::well_line));
        for (int i = 1; i < 4; ++i)
        {
            g.fillRect (r.getX() + r.getWidth() * static_cast<float> (i) / 4.0f, r.getY() + 4.0f, 1.0f, r.getHeight() - 8.0f);
            g.fillRect (r.getX() + 4.0f, r.getY() + r.getHeight() * static_cast<float> (i) / 4.0f, r.getWidth() - 8.0f, 1.0f);
        }

        g.setColour (theme (C::ink_muted));
        g.setFont (Theme::silkscreen (11.0f));
        const auto labels = getLocalBounds().reduced (10, 8);
        g.drawText ("SPACE", labels, juce::Justification::topLeft);
        g.drawText ("GRIT", labels, juce::Justification::bottomRight);
        g.drawText ("DRY", labels, juce::Justification::bottomLeft);

        if (touch)
        {
            const auto dot = juce::Rectangle<float> (24.0f, 24.0f).withCentre (position);
            g.setColour (theme (C::accent));
            g.fillEllipse (dot);
            g.setColour (theme (C::on_key));
            g.drawEllipse (dot, 2.0f);
        }
    }

    void mouseDown (const juce::MouseEvent& e) override { follow (e.position); }
    void mouseDrag (const juce::MouseEvent& e) override { follow (e.position); }

    void mouseUp (const juce::MouseEvent&) override
    {
        if (! latched)
            release();
    }

    // LATCH: on keeps the effect where the finger leaves it; off goes back to dry.
    void setLatched (bool on)
    {
        latched = on;
        if (! on && ! isMouseButtonDown())
            release();
    }

private:
    void release()
    {
        touch = false;
        processor.getEffects().setSpace (0.0f);
        processor.getEffects().setGrit (0.0f);
        repaint();
    }

    void follow (juce::Point<float> p)
    {
        const auto r = getLocalBounds().toFloat();
        position = { juce::jlimit (r.getX(), r.getRight(), p.x), juce::jlimit (r.getY(), r.getBottom(), p.y) };
        touch = true;
        processor.getEffects().setGrit ((position.x - r.getX()) / juce::jmax (1.0f, r.getWidth()));
        processor.getEffects().setSpace (1.0f - (position.y - r.getY()) / juce::jmax (1.0f, r.getHeight()));
        repaint();
    }

    ChanticleerProcessor& processor;
    const Theme& theme;
    juce::Point<float> position;
    bool touch = false, latched = false;
};

//==============================================================================
// OPEN: the saved songs as a list of keys, newest first, over the whole screen.
class ChanticleerEditor::SongPicker final : public juce::Component
{
public:
    SongPicker (const Theme& t, const juce::File& folder, std::function<void (juce::File)> picked)
        : theme (t), onPicked (std::move (picked))
    {
        auto files = folder.findChildFiles (juce::File::findFiles, false, juce::String ("*") + ChanticleerProcessor::songFileExtension);
        std::sort (files.begin(), files.end(), [] (const juce::File& a, const juce::File& b)
                   { return a.getLastModificationTime() > b.getLastModificationTime(); });

        for (const auto& file : files)
        {
            auto* b = keys.add (new juce::TextButton (file.getFileNameWithoutExtension()));
            // A finger that scrolled the list is not a tap on the song under it.
            b->onClick = [this, b, file]
            {
                if (! fingerMoved && ! viewport.isCurrentlyScrollingOnDrag())
                    onPicked (file);
            };
            keyOnly (*b);
            list.addAndMakeVisible (b);
        }
        list.addMouseListener (&watcher, true);
        viewport.setViewedComponent (&list, false);
        viewport.setScrollBarsShown (true, false);
        viewport.setScrollOnDragMode (juce::Viewport::ScrollOnDragMode::all); // drag the list with a finger
        addAndMakeVisible (viewport);

        cancel.setButtonText ("Cancel");
        cancel.onClick = [this] { onPicked ({}); };
        keyOnly (cancel);
        addAndMakeVisible (cancel);
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (theme (C::chassis).withAlpha (0.85f));
        drawPanel (g, theme, box, "Open song");
        if (keys.isEmpty())
        {
            g.setColour (theme (C::ink));
            g.setFont (Theme::body());
            g.drawText ("No saved songs yet. Press SAVE to keep one.", viewport.getBounds(), juce::Justification::centred);
        }
    }

    void resized() override
    {
        box = getLocalBounds().withSizeKeepingCentre (juce::jmin (440, getWidth() - 40), juce::jmin (520, getHeight() - 40));
        auto inner = box.reduced (design::space_4).withTrimmedTop (panelTitle - design::space_4);
        cancel.setBounds (inner.removeFromBottom (design::key_h + 4).removeFromRight (120));
        inner.removeFromBottom (design::space_3);
        viewport.setBounds (inner);

        const int rowH = design::key_h + 4, gap = design::space_2;
        list.setSize (inner.getWidth() - 12, juce::jmax (1, keys.size() * (rowH + gap)));
        for (int i = 0; i < keys.size(); ++i)
            keys[i]->setBounds (0, i * (rowH + gap), list.getWidth(), rowH);
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        if (! box.contains (e.getPosition())) // a tap outside the list closes it
            onPicked ({});
    }

private:
    // Watches every press inside the list (as a listener on it) to tell a tap from a scroll.
    struct ScrollWatcher final : juce::MouseListener
    {
        explicit ScrollWatcher (bool& m) : moved (m) {}
        void mouseDown (const juce::MouseEvent&) override { moved = false; }
        void mouseDrag (const juce::MouseEvent& e) override
        {
            if (e.getDistanceFromDragStart() > 8)
                moved = true;
        }
        bool& moved;
    };

    bool fingerMoved = false;
    ScrollWatcher watcher { fingerMoved };
    const Theme& theme;
    std::function<void (juce::File)> onPicked;
    juce::OwnedArray<juce::TextButton> keys;
    juce::Component list;
    juce::Viewport viewport;
    juce::TextButton cancel;
    juce::Rectangle<int> box;
};

//==============================================================================
ChanticleerEditor::ChanticleerEditor (ChanticleerProcessor& p)
    : AudioProcessorEditor (&p), processor (p)
{
    setLookAndFeel (&lookAndFeel);

    auto key = [this] (juce::TextButton& b, const juce::String& label, std::function<void()> action)
    {
        b.setButtonText (label);
        b.onClick = std::move (action);
        keyOnly (b);
        addAndMakeVisible (b);
    };

    // Mode selector: only Play exists so far; Junior and Studio come later.
    const char* modes[] = { "Junior", "Play", "Studio" };
    for (size_t i = 0; i < modeButtons.size(); ++i)
    {
        key (modeButtons[i], modes[i], [] {});
        modeButtons[i].setEnabled (i == 1);
        modeButtons[i].setToggleState (i == 1, juce::dontSendNotification);
        modeButtons[i].setConnectedEdges ((i > 0 ? juce::Button::ConnectedOnLeft : 0) | (i < 2 ? juce::Button::ConnectedOnRight : 0));
    }

    // Transport (L3): play and stop, tempo, metronome, full screen.
    key (playButton, "Play", [this] { processor.setPlaying (! processor.isPlaying()); updateTransport(); });
    key (tempoDown, "-", [this] { processor.setTempo (std::ceil (processor.getTempo()) - 1.0); processor.commitEdit (ChanticleerProcessor::EditKind::tempo); updateTransport(); });
    key (tempoUp, "+", [this] { processor.setTempo (std::floor (processor.getTempo()) + 1.0); processor.commitEdit (ChanticleerProcessor::EditKind::tempo); updateTransport(); });
    key (recordButton, "Rec", [this] { processor.setRecording (! processor.isRecording()); updateTransport(); });
    recordButton.setTitle ("Record");
    HardwareLookAndFeel::setRecordKey (recordButton);
    tempoDown.setRepeatSpeed (400, 80); // hold to keep changing
    tempoUp.setRepeatSpeed (400, 80);
    key (clickButton, "Metronome", [this] { processor.setClickRunning (! processor.isClickRunning()); updateTransport(); });

    // Full screen for the stage (L1, U3): only the standalone app owns its window.
    if (processor.wrapperType == juce::AudioProcessor::wrapperType_Standalone)
        key (fullScreenButton, "Full screen", [this] { toggleFullScreen(); });

    // Tap a number to type a value; Enter or tapping elsewhere confirms it.
    auto typeable = [this] (juce::Label& l, std::function<void (double)> apply)
    {
        l.setEditable (true, true, false);
        l.setJustificationType (juce::Justification::centredLeft);
        l.setBorderSize ({ 0, 0, 0, 0 });
        l.onEditorShow = [&l]
        {
            if (auto* ed = l.getCurrentTextEditor())
            {
                ed->setInputRestrictions (6, "0123456789.");
                ed->setFont (l.getFont());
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
    typeable (tempoValue, [this] (double v) { processor.setTempo (v); processor.commitEdit (ChanticleerProcessor::EditKind::tempo); });
    typeable (swingValue, [this] (double v) { processor.setSwing (v / 100.0); processor.commitEdit (ChanticleerProcessor::EditKind::swing); });
    typeable (quantizeValue, [this] (double v) { processor.setQuantize (v / 100.0); });
    quantizeValue.setFont (Theme::lcd (14.0f));
    quantizeValue.setJustificationType (juce::Justification::centred);
    quantizeValue.setTitle ("Quantize strength");
    tempoValue.setFont (Theme::lcd (22.0f));
    swingValue.setFont (Theme::lcd (14.0f));
    swingValue.setJustificationType (juce::Justification::centred);
    tempoValue.setTitle ("Tempo in BPM");
    swingValue.setTitle ("Swing");

    // Pads (L1)
    const auto* kit = processor.getKit();
    for (size_t i = 0; i < chanticleer::padSlots.size(); ++i)
    {
        const auto& slot = chanticleer::padSlots[i];
        const int kitIndex = kit != nullptr ? kit->findPad (std::string (slot.id)) : -1;
        pads[i] = std::make_unique<TapPad> (processor, theme, slot, kitIndex);
        addAndMakeVisible (*pads[i]);
    }

    // Sections (L2): tap one and it starts on the next bar; hold Fill for a fill.
    for (size_t i = 0; i < sectionButtons.size(); ++i)
        key (sectionButtons[i], sectionNames[i], [this, i] { processor.queueSection (static_cast<int> (i)); updateSections(); });
    fillButton = std::make_unique<HoldKey>();
    fillButton->setButtonText ("Hold fill");
    fillButton->onHold = [this] (bool down) { pressFill (down); };
    keyOnly (*fillButton);
    addAndMakeVisible (*fillButton);

    // Effects pad (L4)
    effectsPad = std::make_unique<EffectsPad> (processor, theme);
    addAndMakeVisible (*effectsPad);
    key (latchButton, "Latch", [this]
    {
        latchButton.setToggleState (! latchButton.getToggleState(), juce::dontSendNotification);
        effectsPad->setLatched (latchButton.getToggleState());
    });
    latchButton.setTitle ("Latch effects");

    // Mutes (L5): one instrument key per drum group, on (yolk) when muted.
    for (size_t i = 0; i < muteButtons.size(); ++i)
    {
        const auto group = static_cast<DrumFamily> (i);
        key (muteButtons[i], muteNames[i], [this, i, group]
        {
            processor.setGroupMuted (group, ! processor.isGroupMuted (group));
            muteButtons[i].setToggleState (processor.isGroupMuted (group), juce::dontSendNotification);
        });
        muteButtons[i].setTitle (juce::String ("Mute ") + muteNames[i]);
    }
    key (tapButton, "Tap", [this] { tapTempo(); });
    tapButton.setTitle ("Tap tempo");
    tapButton.setTriggeredOnMouseDown (true); // a tap counts when the finger lands

    // Steps
    key (swingDown, "-", [this] { processor.setSwing (processor.getSwing() - 0.01); processor.commitEdit (ChanticleerProcessor::EditKind::swing); updateTransport(); });
    key (swingUp, "+", [this] { processor.setSwing (processor.getSwing() + 0.01); processor.commitEdit (ChanticleerProcessor::EditKind::swing); updateTransport(); });
    swingDown.setRepeatSpeed (400, 80);
    swingUp.setRepeatSpeed (400, 80);
    // Recording (S7): how strongly hits are pulled to the steps, and overdub or replace.
    key (quantizeDown, "-", [this] { processor.setQuantize (processor.getQuantize() - 0.05); updateTransport(); });
    key (quantizeUp, "+", [this] { processor.setQuantize (processor.getQuantize() + 0.05); updateTransport(); });
    quantizeDown.setRepeatSpeed (400, 80);
    quantizeUp.setRepeatSpeed (400, 80);
    key (replaceButton, "Replace", [this] { processor.setReplace (! processor.isReplace()); updateTransport(); });
    replaceButton.setTitle ("Replace the old beat when recording");
    key (clearButton, "Clear", [this] { processor.getPattern().clear(); processor.commitEdit(); stepGrid->repaint(); });
    key (undoButton, "Undo", [this] { undoOrRedo (false); });
    key (redoButton, "Redo", [this] { undoOrRedo (true); });
    stepGrid = std::make_unique<StepGrid> (processor, theme);
    addAndMakeVisible (*stepGrid);

    // Appearance: Light, Dark or System (the default, following Windows).
    const char* looks[] = { "Light", "Dark", "System" };
    for (size_t i = 0; i < appearanceButtons.size(); ++i)
    {
        key (appearanceButtons[i], looks[i], [this, i] { theme.setAppearance (static_cast<Theme::Appearance> (i)); });
        appearanceButtons[i].setConnectedEdges ((i > 0 ? juce::Button::ConnectedOnLeft : 0) | (i < 2 ? juce::Button::ConnectedOnRight : 0));
    }

    // Songs: only the standalone app has a Songs folder; a DAW saves the plugin itself.
    if (processor.getSongsFolder() != juce::File())
    {
        key (newSongButton, "New", [this] { newSongPressed(); });
        key (openSongButton, "Open", [this] { openSongPressed(); });
        key (saveSongButton, "Save", [this] { saveSongPressed(); });
    }

    theme.onChange = [this]
    {
        processor.setAppearance (static_cast<int> (theme.getAppearance()));
        themeChanged();
    };
    seenRestores = processor.getStateRestores();
    theme.setAppearance (static_cast<Theme::Appearance> (processor.getAppearance()));
    updateTransport();
    updateSections();
    updateUndoKeys();

    setWantsKeyboardFocus (true);
    setResizable (true, true);
    setResizeLimits (960, 600, 3840, 2160);

    // Open at the sketch's size, or smaller so it fits a scaled laptop screen.
    int width = 1366, height = 768;
    if (const auto* display = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay())
    {
        const auto area = display->userBounds.toNearestInt();
        width = juce::jlimit (960, 1366, area.getWidth() - 40);
        height = juce::jlimit (600, 768, area.getHeight() - 60);
    }
    setSize (width, height);
    startTimerHz (30);
}

ChanticleerEditor::~ChanticleerEditor()
{
    saveDialog = nullptr;
    songPicker = nullptr;
    theme.onChange = nullptr;
    auto& desktop = juce::Desktop::getInstance();
    if (desktop.getKioskModeComponent() == getTopLevelComponent())
        desktop.setKioskModeComponent (nullptr);
    setLookAndFeel (nullptr);
}

void ChanticleerEditor::parentHierarchyChanged()
{
    if (isShowing())
        grabKeyboardFocus();
}

void ChanticleerEditor::themeChanged()
{
    lookAndFeel.applyTheme();
    mark = theme.createMark();
    for (auto* l : { &tempoValue, &swingValue, &quantizeValue })
    {
        l->setColour (juce::Label::textColourId, theme (C::lcd_ink));
        l->setColour (juce::Label::outlineColourId, juce::Colours::transparentBlack);
    }
    for (size_t i = 0; i < muteButtons.size(); ++i)
        HardwareLookAndFeel::setInstrument (muteButtons[i], theme (instrumentColour (static_cast<DrumFamily> (i))));
    for (size_t i = 0; i < appearanceButtons.size(); ++i)
        appearanceButtons[i].setToggleState (static_cast<size_t> (theme.getAppearance()) == i, juce::dontSendNotification);
    sendLookAndFeelChange();
    repaint();
}

void ChanticleerEditor::updateTransport()
{
    const bool on = processor.isPlaying();
    playButton.setButtonText (on ? "Stop" : "Play");
    playButton.setToggleState (on, juce::dontSendNotification);
    clickButton.setToggleState (processor.isClickRunning(), juce::dontSendNotification);
    recordButton.setToggleState (processor.isRecording(), juce::dontSendNotification);
    replaceButton.setToggleState (processor.isReplace(), juce::dontSendNotification);
    if (! quantizeValue.isBeingEdited())
        quantizeValue.setText (juce::String (juce::roundToInt (processor.getQuantize() * 100.0)) + "%", juce::dontSendNotification);
    if (! tempoValue.isBeingEdited())
        tempoValue.setText (juce::String (processor.getTempo(), 1), juce::dontSendNotification);
    if (! swingValue.isBeingEdited())
        swingValue.setText (juce::String (juce::roundToInt (processor.getSwing() * 100.0)) + "%", juce::dontSendNotification);
    repaint (lcdBox);
}

void ChanticleerEditor::updateSections()
{
    const bool playing = processor.isPlaying();
    const int now = processor.getPlayingSection();
    const int queued = processor.getQueuedSection();
    for (size_t i = 0; i < sectionButtons.size(); ++i)
    {
        const int s = static_cast<int> (i);
        // On: the section playing. A tapped section blinks until its bar comes.
        const bool on = playing ? (s == now || (s == queued && queued != now && blink)) : s == queued;
        if (sectionButtons[i].getToggleState() != on)
            sectionButtons[i].setToggleState (on, juce::dontSendNotification);
    }
    const bool fillOn = processor.isFillPlaying() || processor.isFillHeld() || processor.getShownPattern() == PatternBank::fill;
    if (fillButton->getToggleState() != fillOn)
        fillButton->setToggleState (fillOn, juce::dontSendNotification);
}

void ChanticleerEditor::pressFill (bool down)
{
    if (! down)
    {
        // Letting go always ends the fill, even if playback stopped while it was held.
        processor.setFillHeld (false);
        if (fillShownByHold)
            processor.showPattern (processor.getQueuedSection());
        fillShownByHold = false;
    }
    else if (processor.isPlaying())
    {
        // Playing: the fill plays while held, and its steps show meanwhile.
        processor.setFillHeld (true);
        fillShownByHold = processor.getShownPattern() != PatternBank::fill;
        processor.showPattern (PatternBank::fill);
    }
    else
    {
        // Stopped: a tap shows the fill's steps to edit; another tap goes back.
        const bool showingFill = processor.getShownPattern() == PatternBank::fill;
        processor.showPattern (showingFill ? processor.getQueuedSection() : PatternBank::fill);
    }
    updateSections();
    repaint (stepsPanel);
}

void ChanticleerEditor::tapTempo()
{
    const double bpm = tapTempoCounter.tap (juce::Time::getMillisecondCounterHiRes() / 1000.0);
    if (bpm > 0.0)
    {
        processor.setTempo (std::round (bpm * 10.0) / 10.0);
        processor.commitEdit (ChanticleerProcessor::EditKind::tempo);
        updateTransport();
    }
}

void ChanticleerEditor::undoOrRedo (bool redo)
{
    if (redo)
        processor.redo();
    else
        processor.undo();
    updateTransport();
    updateSections();
    updateUndoKeys();
    repaint (stepsPanel);
}

// The keys are dimmed while there is nothing to undo or redo.
void ChanticleerEditor::updateUndoKeys()
{
    undoButton.setEnabled (processor.canUndo());
    redoButton.setEnabled (processor.canRedo());
}

// Each time round the loop is its own undo, so one bad pass can go without the rest.
void ChanticleerEditor::followRecording()
{
    const bool recording = processor.isRecordingActive();
    const int step = processor.getPlayingStep();
    if ((recording && step < lastRecordedStep) || (wasRecording && ! recording))
    {
        processor.commitEdit();
        updateUndoKeys();
        repaint (stepsPanel);
    }
    if (recording != wasRecording)
        updateTransport(); // the metronome may have gone off with it
    lastRecordedStep = recording ? step : -1;
    wasRecording = recording;
}

juce::String ChanticleerEditor::shownPatternName() const
{
    const int shown = processor.getShownPattern();
    return shown == PatternBank::fill ? juce::String ("Fill") : juce::String (sectionNames[shown]);
}

void ChanticleerEditor::timerCallback()
{
    if (++blinkCount >= 8) // about four times a second
    {
        blinkCount = 0;
        blink = ! blink;
    }
    updateSections();
    followRecording();
    updateUndoKeys();

    // A DAW restored a saved state while the window was open: show it.
    if (const int restores = processor.getStateRestores(); restores != seenRestores)
    {
        seenRestores = restores;
        theme.setAppearance (static_cast<Theme::Appearance> (processor.getAppearance()));
        songChanged();
    }

    // The song's name, and whether it has changes that are not saved yet.
    if (blinkCount % 15 == 0)
    {
        auto line = processor.getSongName();
        const bool dirty = processor.hasUnsavedChanges();
        if (dirty)
            line += juce::String (juce::CharPointer_UTF8 (" \xc2\xb7 not saved"));
        if (dirty && ! wasDirty) // a DAW then knows its project has changed, and offers to save it
            processor.updateHostDisplay (juce::AudioProcessor::ChangeDetails().withNonParameterStateChanged (true));
        wasDirty = dirty;
        if (line != songLine)
        {
            songLine = line;
            repaint (songBox);
        }
    }

    // The section name in the display follows what is playing.
    const int section = processor.getCountInBeat() * 1000 + processor.getPlayingSection() * 10 + processor.getShownPattern();
    if (section != lastLcdState)
    {
        lastLcdState = section;
        repaint (lcdBox);
        repaint (stepsPanel.withHeight (panelTitle));
    }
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
    // Windows repeats a held key: act on the first press only (U5).
    const int code = key.getKeyCode();
    if (heldKeys.contains (code))
        return true;
    heldKeys.add (code);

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

    // Undo and redo (S8). Any other key with Ctrl is not a pad.
    if (key.getModifiers().isCtrlDown() && ! key.getModifiers().isAltDown())
    {
        const auto letter = juce::CharacterFunctions::toUpperCase (static_cast<juce::juce_wchar> (code));
        if (letter == 'Z' || letter == 'Y')
        {
            undoOrRedo (letter == 'Y' || key.getModifiers().isShiftDown());
            return true;
        }
        heldKeys.removeFirstMatchingValue (code);
        return false;
    }

    // By key, not by typed character, so Shift with 1 to 4 still finds those pads.
    const auto c = juce::CharacterFunctions::toUpperCase (static_cast<juce::juce_wchar> (code));
    if (c == 'T')
    {
        tapTempo();
        return true;
    }
    for (size_t i = 0; i < chanticleer::padSlots.size(); ++i)
    {
        if (c != static_cast<juce::juce_wchar> (chanticleer::padSlots[i].key))
            continue;
        pads[i]->hit (key.getModifiers().isShiftDown() ? 1.0f : 0.8f);
        return true;
    }
    heldKeys.removeFirstMatchingValue (code); // not ours: let it repeat
    return false;
}

bool ChanticleerEditor::keyStateChanged (bool)
{
    for (int i = heldKeys.size(); --i >= 0;)
        if (! juce::KeyPress::isKeyCurrentlyDown (heldKeys[i]))
            heldKeys.remove (i);
    return false;
}

void ChanticleerEditor::paint (juce::Graphics& g)
{
    g.fillAll (theme (C::chassis));

    // Top bar: the rooster, the name and the model code.
    g.setColour (theme (C::line));
    g.fillRect (header.withTop (header.getBottom() - 1));
    if (mark != nullptr)
        mark->drawWithin (g, markBox.toFloat(), juce::RectanglePlacement::centred, 1.0f);
    g.setColour (theme (C::ink));
    g.setFont (Theme::label (24.0f, true).withExtraKerningFactor (0.1f));
    g.drawText ("CHANTICLEER", wordmarkBox, juce::Justification::centredLeft);
    g.setColour (theme (C::accent));
    g.fillRoundedRectangle (chipBox.toFloat(), static_cast<float> (design::radius_sm));
    g.setColour (theme (C::on_key));
    g.setFont (Theme::lcd (12.0f));
    g.drawText ("CK-16", chipBox, juce::Justification::centred);

    // The display: BPM (typeable), then the kit and the section.
    drawLcd (g, theme, lcdBox.toFloat());
    {
        auto r = lcdBox.reduced (14, 0).withTrimmedLeft (tempoValue.getRight() - lcdBox.getX() - 10);
        g.setColour (theme (C::lcd_ink));
        g.setFont (Theme::lcd (14.0f));
        juce::String info = "BPM";
        const int playing = processor.getPlayingSection();
        info += "  " + (processor.getCountInBeat() > 0 ? "COUNT " + juce::String (processor.getCountInBeat())
                         : processor.isFillPlaying() ? juce::String ("FILL")
                                                   : juce::String (sectionNames[playing >= 0 ? playing : processor.getQueuedSection()]).toUpperCase());
        g.drawFittedText (info, r, juce::Justification::centredLeft, 1, 0.9f);
    }

    const auto* kit = processor.getKit();
    drawPanel (g, theme, padsPanel, kit != nullptr ? juce::String (juce::CharPointer_UTF8 ("Pads \xc2\xb7 A3 ")) + juce::String (kit->name)
                                                   : juce::String (juce::CharPointer_UTF8 ("Pads \xc2\xb7 the factory kit could not be loaded")));
    drawPanel (g, theme, sectionsPanel, juce::CharPointer_UTF8 ("Sections \xc2\xb7 switch on the next bar"));
    drawPanel (g, theme, effectsPanel, juce::CharPointer_UTF8 ("FX \xc2\xb7 X grit \xc2\xb7 Y space"));
    drawPanel (g, theme, mutesPanel, juce::CharPointer_UTF8 ("Mute \xc2\xb7 tempo"));
    drawPanel (g, theme, stepsPanel, juce::String (juce::CharPointer_UTF8 ("Steps \xc2\xb7 ")) + shownPatternName());

    // Swing: a small display between its - and + keys, with its name.
    g.setColour (theme (C::ink_muted));
    g.setFont (Theme::silkscreen());
    g.drawText ("SWING", swingDown.getBounds().withX (swingDown.getX() - 60).withWidth (52), juce::Justification::centredRight);
    drawLcd (g, theme, swingLcdBox.toFloat());
    g.setColour (theme (C::ink_muted));
    g.setFont (Theme::silkscreen());
    g.drawText ("QUANT", quantizeDown.getBounds().withX (quantizeDown.getX() - 60).withWidth (52), juce::Justification::centredRight);
    drawLcd (g, theme, quantizeLcdBox.toFloat());

    // Footer: what is running, and the appearance switch.
    g.setColour (theme (C::line));
    g.fillRect (footer.withHeight (1));
    g.setColour (theme (C::ink_muted));
    g.setFont (Theme::silkscreen());
    auto songArea = songBox;
    g.drawText ("SONG", songArea.removeFromLeft (52), juce::Justification::centredLeft);
    g.setColour (theme (C::ink));
    g.setFont (Theme::body (15.0f));
    g.drawFittedText (songLine, songArea, juce::Justification::centredLeft, 1, 0.9f);

    g.setColour (theme (C::ink_muted));
    g.setFont (Theme::body (13.0f));
    const bool standalone = processor.wrapperType == juce::AudioProcessor::wrapperType_Standalone;
    const double rate = processor.getSampleRate();
    juce::String status = standalone ? "Standalone" : "VST3 plugin";
    if (rate > 0.0)
        status += juce::String (juce::CharPointer_UTF8 (" \xc2\xb7 ")) + juce::String (rate / 1000.0, 1) + " kHz";
    g.drawText (status, statusBox, juce::Justification::centredRight);
    g.setFont (Theme::body (15.0f));
    g.drawText ("Appearance", appearanceButtons[0].getBounds().withX (appearanceButtons[0].getX() - 112).withWidth (100),
                juce::Justification::centredRight);
}

void ChanticleerEditor::resized()
{
    const int m = design::space_4;
    const int keyH = design::key_h;
    auto area = getLocalBounds();

    // Top bar
    header = area.removeFromTop (64);
    {
        auto bar = header.reduced (m + 4, (64 - keyH) / 2);
        markBox = bar.removeFromLeft (28).withSizeKeepingCentre (24, 24);
        bar.removeFromLeft (10);
        wordmarkBox = chipBox = {};
        if (getWidth() >= 1120) // in a small window only the rooster stays, so every key fits
        {
            wordmarkBox = bar.removeFromLeft (176);
            chipBox = bar.removeFromLeft (52).withSizeKeepingCentre (52, 22);
        }
        bar.removeFromLeft (design::space_6);

        if (fullScreenButton.isVisible())
        {
            fullScreenButton.setBounds (bar.removeFromRight (148));
            bar.removeFromRight (design::space_2);
        }
        clickButton.setBounds (bar.removeFromRight (124));
        bar.removeFromRight (design::space_6);
        tempoUp.setBounds (bar.removeFromRight (44));
        bar.removeFromRight (design::space_1);
        lcdBox = bar.removeFromRight (juce::jlimit (200, 260, bar.getWidth() - 400)).expanded (0, 2);
        bar.removeFromRight (design::space_1);
        tempoDown.setBounds (bar.removeFromRight (44));
        bar.removeFromRight (design::space_2);
        recordButton.setBounds (bar.removeFromRight (76));
        bar.removeFromRight (design::space_2);
        playButton.setBounds (bar.removeFromRight (96));
        bar.removeFromRight (design::space_6);

        // The mode selector only when there is room for it.
        const bool roomForModes = bar.getWidth() >= 3 * 72;
        const int modeW = juce::jmin (84, bar.getWidth() / 3);
        for (size_t i = 0; i < modeButtons.size(); ++i)
        {
            modeButtons[i].setVisible (roomForModes);
            if (roomForModes)
                modeButtons[i].setBounds (bar.getX() + static_cast<int> (i) * modeW, bar.getY(), modeW, keyH);
        }
        tempoValue.setBounds (lcdBox.getX() + 12, lcdBox.getY() + 4, 72, lcdBox.getHeight() - 8);
    }

    // Footer
    footer = area.removeFromBottom (52);
    {
        auto f = footer.reduced (m, (52 - keyH) / 2);
        for (int i = 2; i >= 0; --i)
            appearanceButtons[static_cast<size_t> (i)].setBounds (f.removeFromRight (84));
        f.removeFromRight (112 + design::space_6); // "Appearance"

        if (saveSongButton.isVisible())
        {
            for (auto* b : { &newSongButton, &openSongButton, &saveSongButton })
            {
                b->setBounds (f.removeFromLeft (84));
                f.removeFromLeft (design::space_2);
            }
            f.removeFromLeft (design::space_4);
        }
        statusBox = f.removeFromRight (juce::jmin (200, f.getWidth() / 3));
        songBox = f.withTrimmedRight (design::space_4);
    }
    if (songPicker != nullptr)
        songPicker->setBounds (getLocalBounds());

    area = area.reduced (m);

    // Upper half: pads on the left; sections, effects and mutes on the right.
    const int topH = juce::jlimit (260, 380, area.getHeight() * 52 / 100);
    auto top = area.removeFromTop (topH);
    area.removeFromTop (m);
    stepsPanel = area;

    padsPanel = top.removeFromLeft (top.getWidth() * 42 / 100);
    top.removeFromLeft (m);
    {
        auto grid = padsPanel.reduced (m).withTrimmedTop (panelTitle - m);
        const int gap = design::space_2;
        const int w = (grid.getWidth() - 3 * gap) / 4, h = (grid.getHeight() - 3 * gap) / 4;
        for (int i = 0; i < 16; ++i)
            pads[static_cast<size_t> (i)]->setBounds (grid.getX() + (i % 4) * (w + gap), grid.getY() + (i / 4) * (h + gap), w, h);
    }

    sectionsPanel = top.removeFromTop (panelTitle + keyH + m);
    top.removeFromTop (m);
    {
        auto row = sectionsPanel.reduced (m).withTrimmedTop (panelTitle - m);
        const int gap = design::space_2;
        const int fillW = 112;
        const int w = (row.getWidth() - fillW - design::space_6 - 4 * gap) / 5;
        fillButton->setBounds (row.removeFromRight (fillW));
        for (size_t i = 0; i < sectionButtons.size(); ++i)
        {
            sectionButtons[i].setBounds (row.removeFromLeft (w));
            row.removeFromLeft (gap);
        }
    }

    mutesPanel = top.removeFromRight (2 * 84 + design::space_2 + 2 * m);
    top.removeFromRight (m);
    effectsPanel = top;
    {
        auto fxArea = effectsPanel.reduced (m).withTrimmedTop (panelTitle - m);
        auto side = fxArea.removeFromRight (112);
        fxArea.removeFromRight (design::space_2);
        latchButton.setBounds (side.removeFromTop (juce::jmin (keyH + 4, side.getHeight())));
        effectsPad->setBounds (fxArea);
    }
    {
        auto col = mutesPanel.reduced (m).withTrimmedTop (panelTitle - m);
        const int gap = design::space_2;
        const int w = (col.getWidth() - gap) / 2;
        const int h = juce::jmin (keyH + 4, (col.getHeight() - 2 * gap) / 3);
        for (size_t i = 0; i < muteButtons.size(); ++i)
            muteButtons[i].setBounds (col.getX() + static_cast<int> (i % 2) * (w + gap), col.getY() + static_cast<int> (i / 2) * (h + gap), w, h);
        tapButton.setBounds (col.getX(), col.getBottom() - h, col.getWidth(), h);
    }

    // Steps: swing and Clear in the panel's title row, the rows below.
    {
        auto titleRow = stepsPanel.reduced (m, 0).withTop (stepsPanel.getY() + 6).withHeight (keyH - 4);
        const bool roomy = titleRow.getWidth() >= 1080;
        const int gap = roomy ? design::space_6 : design::space_3;
        clearButton.setBounds (titleRow.removeFromRight (roomy ? 88 : 72));
        titleRow.removeFromRight (gap);
        auto number = [&titleRow] (juce::TextButton& down, juce::Rectangle<int>& lcd, juce::Label& value, juce::TextButton& up)
        {
            up.setBounds (titleRow.removeFromRight (40));
            titleRow.removeFromRight (design::space_1);
            lcd = titleRow.removeFromRight (56);
            value.setBounds (lcd.reduced (4, 3));
            titleRow.removeFromRight (design::space_1);
            down.setBounds (titleRow.removeFromRight (40));
            titleRow.removeFromRight (60); // its name
        };
        number (swingDown, swingLcdBox, swingValue, swingUp);
        titleRow.removeFromRight (gap - 8);
        number (quantizeDown, quantizeLcdBox, quantizeValue, quantizeUp);
        titleRow.removeFromRight (gap - 8);
        replaceButton.setBounds (titleRow.removeFromRight (84));
        titleRow.removeFromRight (gap);
        redoButton.setBounds (titleRow.removeFromRight (roomy ? 76 : 60));
        titleRow.removeFromRight (design::space_2);
        undoButton.setBounds (titleRow.removeFromRight (roomy ? 76 : 60));
        stepGrid->setBounds (stepsPanel.reduced (m, 0).withTrimmedTop (keyH + 8).withTrimmedBottom (m - 4));
    }
}

//==============================================================================
// Songs
void ChanticleerEditor::showMessage (const juce::String& title, const juce::String& text)
{
    juce::AlertWindow::showAsync (juce::MessageBoxOptions().withTitle (title).withMessage (text).withButton ("OK")
                                      .withAssociatedComponent (this), nullptr); // this: the dialog takes the app's look
}

void ChanticleerEditor::confirmDiscard (std::function<void()> then)
{
    if (! processor.hasUnsavedChanges())
    {
        then();
        return;
    }
    juce::AlertWindow::showAsync (juce::MessageBoxOptions()
                                      .withTitle ("Changes not saved")
                                      .withMessage ("\"" + processor.getSongName() + "\" has changes that are not saved. They will be lost.")
                                      .withButton ("Lose changes")
                                      .withButton ("Cancel")
                                      .withAssociatedComponent (this),
                                  [safe = juce::Component::SafePointer<ChanticleerEditor> (this), then] (int result)
                                  {
                                      if (safe != nullptr && result == 1)
                                          then();
                                  });
}

void ChanticleerEditor::songChanged()
{
    songLine.clear();
    blinkCount = 0;
    updateTransport();
    updateSections();
    repaint();
    grabKeyboardFocus();
}

void ChanticleerEditor::newSongPressed()
{
    confirmDiscard ([this]
    {
        processor.newSong();
        songChanged();
    });
}

void ChanticleerEditor::openSongPressed()
{
    confirmDiscard ([this]
    {
        songPicker = std::make_unique<SongPicker> (theme, processor.getSongsFolder(), [this] (juce::File file)
        {
            // Close the list after this click has finished, then open the song.
            juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<ChanticleerEditor> (this), file]
            {
                if (safe == nullptr)
                    return;
                safe->songPicker = nullptr;
                if (file != juce::File())
                    safe->openSong (file);
                else
                    safe->grabKeyboardFocus();
            });
        });
        addAndMakeVisible (*songPicker);
        songPicker->setBounds (getLocalBounds());
    });
}

void ChanticleerEditor::openSong (const juce::File& file)
{
    const auto result = processor.loadSong (file);
    if (result.failed())
        showMessage ("Can't open \"" + file.getFileNameWithoutExtension() + "\"", result.getErrorMessage());
    songChanged();
}

void ChanticleerEditor::saveSongPressed()
{
    saveDialog = std::make_unique<juce::AlertWindow> ("Save song", "Name this song.", juce::MessageBoxIconType::NoIcon);
    saveDialog->setLookAndFeel (&lookAndFeel);
    saveDialog->addTextEditor ("name", processor.getSongFile() != juce::File() ? processor.getSongName() : juce::String());
    saveDialog->addButton ("Save", 1, juce::KeyPress (juce::KeyPress::returnKey));
    saveDialog->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
    saveDialog->enterModalState (true, juce::ModalCallbackFunction::create ([safe = juce::Component::SafePointer<ChanticleerEditor> (this)] (int result)
    {
        if (safe == nullptr || safe->saveDialog == nullptr)
            return;
        const auto name = juce::File::createLegalFileName (safe->saveDialog->getTextEditorContents ("name").trim());
        juce::MessageManager::callAsync ([safe] { if (safe != nullptr) safe->saveDialog = nullptr; });

        if (result != 1)
            return;
        if (name.isEmpty())
        {
            safe->showMessage ("Not saved", "Give the song a name to save it.");
            return;
        }

        const auto file = safe->processor.getSongsFolder().getChildFile (name + ChanticleerProcessor::songFileExtension);
        if (file.existsAsFile() && file != safe->processor.getSongFile())
        {
            juce::AlertWindow::showAsync (juce::MessageBoxOptions()
                                              .withTitle ("Replace \"" + name + "\"?")
                                              .withMessage ("A song with this name already exists. Saving replaces it.")
                                              .withButton ("Replace")
                                              .withButton ("Cancel")
                                              .withAssociatedComponent (safe.getComponent()),
                                          [safe, file] (int r)
                                          {
                                              if (safe != nullptr && r == 1)
                                                  safe->writeSong (file);
                                          });
            return;
        }
        safe->writeSong (file);
    }), false);
}

void ChanticleerEditor::writeSong (const juce::File& file)
{
    const auto result = processor.saveSong (file);
    if (result.failed())
        showMessage ("Not saved", result.getErrorMessage());
    songChanged();
}