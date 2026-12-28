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
constexpr const char* variationNames[PatternBank::numVariations] = { "A", "B" };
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

        // In a small window the name goes above the key letter, so both can be read.
        const bool narrow = getWidth() < 90;
        const auto inner = r.reduced (narrow ? 7.0f : 10.0f, narrow ? 4.0f : 8.0f).withTrimmedBottom (5.0f);
        g.setColour (theme (C::on_key).withMultipliedAlpha (alpha));
        g.setFont (Theme::label (15.0f, true));
        g.drawFittedText (padLabel (slot), (narrow ? inner.withHeight (16.0f) : inner.withTrimmedRight (30.0f)).toNearestInt(),
                          narrow ? juce::Justification::centredLeft : juce::Justification::bottomLeft, narrow ? 1 : 2, narrow ? 0.7f : 0.85f);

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
// one bar of steps at a time, for the pattern shown. Tap a step: off, on, accent,
// off. Drag up or down to set its loudness. Tap a row's pad key to hear the pad. When
// the kit has more pads than fit, a key above the pad names turns to the next rows.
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
        const int columns = processor.getStepsPerBar();
        const int first = bar * columns;
        const int length = pattern.getLength();
        const int playing = isShownPlaying() ? processor.getPlayingStep() - first : -1; // in this bar
        const float radius = static_cast<float> (design::radius_md);

        // LEDs above the columns: the step playing now.
        for (int s = 0; s < columns; ++s)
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
            // The count, from 1 in every block.
            g.setColour (theme (C::ink_muted));
            g.setFont (Theme::silkscreen());
            g.drawText (juce::String (s % stepsPerBlock() + 1), juce::Rectangle<float> (led.getRight() + 3.0f, led.getCentreY() - 7.0f, 14.0f, 14.0f), juce::Justification::centredLeft, false);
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

            for (int s = 0; s < columns; ++s)
            {
                const auto cell = cellBounds (row, s).toFloat();
                if (first + s >= length) // past the end of the pattern
                {
                    g.setColour (theme (C::line));
                    g.drawRoundedRectangle (cell, radius, 1.0f);
                    continue;
                }
                const auto step = pattern.get (padSlot, first + s);

                // Groups of steps alternate key and panel, so the beats read at a glance.
                g.setColour (theme (groupOf (s) % 2 == 0 ? C::key : C::panel));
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
            const int columns = processor.getStepsPerBar();
            for (int s = 0; s < columns; ++s)
                if (bar * columns + s < processor.getPattern().getLength() && cellBounds (row, s).expanded (gap / 2 + 2, gap / 2).contains (pos))
                {
                    press.pattern = &processor.getPattern();
                    press.row = slotAt (row);
                    press.step = bar * columns + s;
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

    // A longer pattern shows one bar at a time. While it plays, the bar follows the
    // music, until a bar key is tapped; the next Play or section follows again.
    int getNumBars() const
    {
        const int columns = processor.getStepsPerBar();
        return juce::jlimit (1, ChanticleerProcessor::maxBars, (processor.getPattern().getLength() + columns - 1) / columns);
    }
    int getBar() const noexcept { return bar; }
    void showBar (int newBar)
    {
        following = false;
        bar = juce::jlimit (0, getNumBars() - 1, newBar);
        repaint();
    }

private:
    bool isShownPlaying() const { return processor.getPlayingStep() >= 0 && processor.getPlayingPattern() == processor.getShownPattern(); }

    // The blocks of a bar: 4 steps in 4/4, 3 in 3/4, 5 in 5/4 and so on.
    int stepsPerBlock() const { return chanticleer::metres[static_cast<size_t> (processor.getMetre())].stepsPerBlock; }
    int groupOf (int s) const { return s / stepsPerBlock(); }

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
        const int columns = processor.getStepsPerBar();
        const float cellW = static_cast<float> (getWidth() - left - groupOf (columns - 1) * groupGap - (columns - 1) * gap) / static_cast<float> (columns);
        const int x = left + static_cast<int> (static_cast<float> (s) * (cellW + gap)) + groupOf (s) * groupGap;
        return { x, ledRow() + r * rowHeight() + gap / 2, static_cast<int> (cellW), rowHeight() - gap };
    }

    void timerCallback() override
    {
        const int now = processor.getPlayingStep();
        const auto* shown = &processor.getPattern();
        if (shown != lastPattern || (now >= 0 && lastStep < 0))
        {
            following = true;
            if (shown != lastPattern)
                bar = 0;
        }
        if (following && isShownPlaying())
            bar = now / processor.getStepsPerBar();
        bar = juce::jlimit (0, getNumBars() - 1, bar);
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
    int bar = 0;
    bool following = true;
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

        if (touch || ghost)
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

    // While a song moves the effects, the pad shows where they are.
    void followSong()
    {
        if (touch)
            return;
        const auto r = getLocalBounds().toFloat();
        const float space = processor.getEffects().getSpace(), grit = processor.getEffects().getGrit();
        const bool on = processor.isSongPlaying() && (space > 0.0f || grit > 0.0f);
        const juce::Point<float> at (r.getX() + grit * r.getWidth(), r.getBottom() - space * r.getHeight());
        if (on != ghost || (on && at != position))
        {
            ghost = on;
            position = at;
            repaint();
        }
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
    bool touch = false, latched = false, ghost = false;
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
// EDIT: length, metre, copy and paste for the pattern shown (S1, S4, S5, S8), over
// the whole screen. A tap outside it, or DONE, closes it.
class ChanticleerEditor::PatternEditor final : public juce::Component
{
public:
    PatternEditor (ChanticleerProcessor& p, const Theme& t, std::optional<chanticleer::PatternData>& clip)
        : processor (p), theme (t), clipboard (clip)
    {
        auto key = [this] (juce::TextButton& b, const juce::String& label, std::function<void()> action)
        {
            b.setButtonText (label);
            b.onClick = std::move (action);
            keyOnly (b);
            addAndMakeVisible (b);
        };

        key (barLess, "- Bar", [this] { changeLength (-processor.getStepsPerBar()); });
        key (stepLess, "- 1", [this] { changeLength (-1); });
        key (stepMore, "+ 1", [this] { changeLength (1); });
        key (barMore, "+ Bar", [this] { changeLength (processor.getStepsPerBar()); });

        for (size_t m = 0; m < metreKeys.size(); ++m)
            key (metreKeys[m], chanticleer::metres[m].name, [this, m] { processor.setMetre (static_cast<int> (m)); changed(); });

        key (copy, "Copy", [this] { clipboard = processor.getPattern().getData(); refresh(); });
        key (paste, "Paste", [this]
        {
            if (clipboard.has_value())
            {
                processor.getPattern().setData (*clipboard);
                changed();
            }
        });
        key (twice, "Double", [this]
        {
            // The pattern twice in a row, to vary the second half.
            auto data = processor.getPattern().getData();
            const int length = data.length;
            if (length * 2 > processor.getMaxSteps())
                return;
            for (auto& row : data.cells)
                std::copy_n (row.begin(), length, row.begin() + length);
            data.length = length * 2;
            processor.getPattern().setData (data);
            changed();
        });
        key (clear, "Clear", [this] { processor.getPattern().clear(); changed(); });

        key (toOther, "Copy to B", [this]
        {
            const int shown = processor.getShownPattern();
            if (shown == PatternBank::fill)
                return;
            processor.getPattern (shown ^ 1).setData (processor.getPattern().getData());
            processor.queuePart (shown ^ 1);
            changed();
        });
        key (rename, "Rename", [this] { if (onRename) onRename(); });
        key (done, "Done", [this] { if (onClose) onClose(); });
        refresh();
    }

    std::function<void()> onChange, onRename, onClose;
    std::function<juce::String()> getName;

    void refresh()
    {
        const int length = processor.getPattern().getLength();
        const int shown = processor.getShownPattern();
        const bool isFill = shown == PatternBank::fill;
        barLess.setEnabled (length > processor.getStepsPerBar());
        stepLess.setEnabled (length > 1);
        stepMore.setEnabled (length < processor.getMaxSteps());
        barMore.setEnabled (length < processor.getMaxSteps());
        for (size_t m = 0; m < metreKeys.size(); ++m)
            metreKeys[m].setToggleState (static_cast<int> (m) == processor.getMetre(), juce::dontSendNotification);
        paste.setEnabled (clipboard.has_value());
        twice.setEnabled (length * 2 <= processor.getMaxSteps());
        toOther.setButtonText (isFill || shown % 2 == 0 ? "Copy to B" : "Copy to A");
        toOther.setEnabled (! isFill);
        rename.setEnabled (! isFill);
        repaint();
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (theme (C::chassis).withAlpha (0.6f));
        drawPanel (g, theme, box, juce::String (juce::CharPointer_UTF8 ("Edit \xc2\xb7 ")) + (getName ? getName() : juce::String()));
        g.setColour (theme (C::ink_muted));
        g.setFont (Theme::silkscreen());
        const char* names[] = { "LENGTH", "METRE", "PATTERN", "SECTION" };
        for (size_t i = 0; i < rowNames.size(); ++i)
            g.drawText (names[i], rowNames[i], juce::Justification::centredLeft);

        drawLcd (g, theme, lcd.toFloat());
        g.setColour (theme (C::lcd_ink));
        g.setFont (Theme::lcd (16.0f));
        const int length = processor.getPattern().getLength(), perBar = processor.getStepsPerBar();
        auto text = juce::String (length) + (length == 1 ? " step" : " steps");
        if (length % perBar == 0)
            text << juce::String (juce::CharPointer_UTF8 (" \xc2\xb7 ")) << length / perBar << (length == perBar ? " bar" : " bars");
        g.drawFittedText (text, lcd.reduced (6, 0), juce::Justification::centred, 1, 0.8f);
    }

    void resized() override
    {
        const int rowH = design::touch_min, gap = design::space_2;
        box = getLocalBounds().withSizeKeepingCentre (juce::jmin (640, getWidth() - 40), panelTitle + 5 * (rowH + design::space_3) + design::space_2);
        auto inner = box.reduced (design::space_4, 0).withTrimmedTop (panelTitle);
        auto row = [&] (size_t index)
        {
            auto r = inner.removeFromTop (rowH);
            inner.removeFromTop (design::space_3);
            rowNames[index] = r.removeFromLeft (88);
            return r;
        };
        auto spread = [gap] (juce::Rectangle<int> r, std::initializer_list<juce::Component*> keys)
        {
            const int n = static_cast<int> (keys.size());
            const int w = (r.getWidth() - (n - 1) * gap) / n;
            for (auto* k : keys)
            {
                k->setBounds (r.removeFromLeft (w));
                r.removeFromLeft (gap);
            }
        };

        auto lengthRow = row (0);
        const int w = 72;
        barLess.setBounds (lengthRow.removeFromLeft (w));
        lengthRow.removeFromLeft (gap);
        stepLess.setBounds (lengthRow.removeFromLeft (w - 16));
        barMore.setBounds (lengthRow.removeFromRight (w));
        lengthRow.removeFromRight (gap);
        stepMore.setBounds (lengthRow.removeFromRight (w - 16));
        lcd = lengthRow.reduced (gap, 0);

        spread (row (1), { &metreKeys[0], &metreKeys[1], &metreKeys[2], &metreKeys[3], &metreKeys[4] });
        spread (row (2), { &copy, &paste, &twice, &clear });
        spread (row (3), { &toOther, &rename });
        done.setBounds (inner.removeFromTop (rowH).removeFromRight (120));
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        if (! box.contains (e.getPosition()) && onClose)
            onClose();
    }

private:
    void changed()
    {
        processor.commitEdit();
        refresh();
        if (onChange)
            onChange();
    }

    // By a bar: to the next whole bar.
    void changeLength (int by)
    {
        auto& pattern = processor.getPattern();
        const int perBar = processor.getStepsPerBar(), length = pattern.getLength();
        int wanted = length + by;
        if (by == perBar)
            wanted = (length / perBar + 1) * perBar;
        else if (by == -perBar)
            wanted = juce::jmax (perBar, ((length - 1) / perBar) * perBar);
        pattern.setLength (juce::jlimit (1, processor.getMaxSteps(), wanted));
        changed();
    }

    ChanticleerProcessor& processor;
    const Theme& theme;
    std::optional<chanticleer::PatternData>& clipboard;
    juce::TextButton barLess, stepLess, stepMore, barMore, copy, paste, twice, clear, toOther, rename, done;
    std::array<juce::TextButton, chanticleer::metres.size()> metreKeys;
    std::array<juce::Rectangle<int>, 4> rowNames;
    juce::Rectangle<int> box, lcd;
};

//==============================================================================
// The song lane (M2, S6): the song as a row of blocks. Tap a block to pick it, drag it
// to move it. On the ruler above, tap a bar to start there, or drag to loop those bars.
// The keys below change the block picked.
class ChanticleerEditor::SongLane final : public juce::Component, private juce::Timer
{
public:
    SongLane (ChanticleerProcessor& p, const Theme& t) : processor (p), theme (t)
    {
        auto key = [this] (juce::TextButton& b, const juce::String& label, const juce::String& title, std::function<void()> action)
        {
            b.setButtonText (label);
            b.setTitle (title);
            b.onClick = std::move (action);
            keyOnly (b);
            HardwareLookAndFeel::setSmallText (b);
            addAndMakeVisible (b);
        };
        key (barsLess, "-", "Fewer bars", [this] { changeBars (-1); });
        key (barsMore, "+", "More bars", [this] { changeBars (1); });
        key (tempoLess, "-", "Block tempo down", [this] { changeTempo (-1.0); });
        key (tempoMore, "+", "Block tempo up", [this] { changeTempo (1.0); });
        key (tempoOwn, "Song", "Block tempo; tap for the song's tempo", [this] { edit ([] (auto& b) { b.tempo = 0.0; }); });
        for (auto* b : { &barsLess, &barsMore, &tempoLess, &tempoMore })
            b->setRepeatSpeed (400, 120);
        key (fillKey, "Fill end", "End the block with a fill", [this] { edit ([] (auto& b) { b.fillAtEnd = ! b.fillAtEnd; }); });
        for (size_t i = 0; i < mutes.size(); ++i)
            key (mutes[i], muteNames[i], juce::String ("Mute ") + muteNames[i] + " in this block", [this, i]
            {
                // For the whole block: a recorded change of this mute goes too.
                edit ([i] (auto& b)
                {
                    const int bit = 1 << i;
                    const bool on = (b.mutes & bit) == 0;
                    b.mutes = on ? b.mutes | bit : b.mutes & ~bit;
                    for (auto& m : b.moves)
                        if (m.kind == chanticleer::SongMove::Kind::mutes)
                            m.number = on ? m.number | bit : m.number & ~bit;
                });
            });
        key (copyKey, "Copy", "Copy the block after itself", [this]
        {
            auto blocks = processor.getSongPlan()->getBlocks();
            if (! hasPicked() || blocks.size() >= static_cast<size_t> (chanticleer::SongPlan::maxBlocks))
                return;
            const auto copied = blocks[static_cast<size_t> (picked)];
            blocks.insert (blocks.begin() + picked + 1, copied);
            ++picked;
            setBlocks (std::move (blocks));
        });
        key (deleteKey, "Delete", "Delete the block", [this]
        {
            auto blocks = processor.getSongPlan()->getBlocks();
            if (! hasPicked())
                return;
            blocks.erase (blocks.begin() + picked);
            picked = juce::jmin (picked, static_cast<int> (blocks.size()) - 1);
            setBlocks (std::move (blocks));
        });
        key (dryKey, "Clear moves", "Clear the block's recorded moves", [this]
        {
            edit ([] (auto& b) { b.moves.clear(); b.fills.clear(); b.space = b.grit = 0.0f; });
        });
        keyOnly (*this);
        refresh();
        startTimerHz (30);
    }

    std::function<void()> onChange;
    std::function<juce::String (int)> getPartName;

    // ADD: the section picked above, after the block picked, for as long as its pattern
    // or four bars.
    void addBlock()
    {
        auto blocks = processor.getSongPlan()->getBlocks();
        if (blocks.size() >= static_cast<size_t> (chanticleer::SongPlan::maxBlocks))
            return;
        chanticleer::SongBlock block;
        block.part = processor.getQueuedPart();
        block.bars = 4;
        const int at = hasPicked() ? picked + 1 : static_cast<int> (blocks.size());
        blocks.insert (blocks.begin() + at, block);
        picked = at;
        setBlocks (std::move (blocks));
        reveal (picked);
    }

    // After any change of the song, here or by undo.
    void refresh()
    {
        const auto plan = processor.getSongPlan();
        const auto& blocks = plan->getBlocks();
        picked = juce::jlimit (-1, static_cast<int> (blocks.size()) - 1, picked);
        const bool any = hasPicked();
        for (auto* c : getChildren())
            c->setEnabled (any);
        if (any)
        {
            const auto& b = blocks[static_cast<size_t> (picked)];
            barsLess.setEnabled (b.bars > 1);
            barsMore.setEnabled (b.bars < chanticleer::SongBlock::maxBars);
            tempoOwn.setButtonText (b.tempo > 0.0 ? juce::String (juce::roundToInt (b.tempo)) + " BPM" : juce::String ("Song BPM"));
            tempoOwn.setToggleState (b.tempo > 0.0, juce::dontSendNotification);
            fillKey.setToggleState (b.fillAtEnd, juce::dontSendNotification);
            for (size_t i = 0; i < mutes.size(); ++i)
                mutes[i].setToggleState ((b.mutes & (1 << i)) != 0, juce::dontSendNotification);
            dryKey.setEnabled (b.hasMoves());
        }
        repaint();
    }

    void songOpened()
    {
        picked = -1;
        scroll = 0;
        refresh();
    }

    void paint (juce::Graphics& g) override
    {
        const auto plan = processor.getSongPlan();
        const auto& blocks = plan->getBlocks();
        const float radius = static_cast<float> (design::radius_sm);
        drawWell (g, theme, lane.toFloat().expanded (2.0f), theme (C::well), static_cast<float> (design::radius_md));

        if (processor.isPerforming())
        {
            g.setColour (theme (C::rec_well));
            g.fillRoundedRectangle (lane.toFloat(), radius);
            g.setColour (theme (C::rec));
            g.drawRoundedRectangle (lane.toFloat().reduced (1.0f), radius, 2.0f);
            const double at = processor.getSongPosition();
            message (g, at < 0.0 ? juce::String ("Get ready") : "Recording your performance " + juce::String (juce::CharPointer_UTF8 ("\xc2\xb7 bar ")) + juce::String (static_cast<int> (at) + 1));
            return;
        }
        if (blocks.empty())
        {
            message (g, "Press REC to play a song live, or pick a section and press ADD");
            return;
        }

        const auto edges = getEdges();
        const double now = processor.isSongPlaying() ? processor.getSongPosition() : -1.0;
        juce::Graphics::ScopedSaveState clip (g);
        g.reduceClipRegion (ruler.getUnion (lane));

        // Ruler: the loop, the bar where each block starts, and where Play starts.
        const int bars = plan->getNumBars();
        const int from = juce::jmin (processor.getSongLoopFrom(), bars), to = juce::jmin (processor.getSongLoopTo(), bars);
        if (to > from)
        {
            const int x1 = xAt (from, edges, *plan), x2 = xAt (to, edges, *plan);
            g.setColour (processor.isSongLoopOn() ? theme (C::accent) : theme (C::line));
            g.fillRoundedRectangle (juce::Rectangle<int> (x1, ruler.getY() + 2, x2 - x1, ruler.getHeight() - 6).toFloat(), radius);
        }
        g.setFont (Theme::lcd (12.0f));
        for (size_t i = 0; i < blocks.size(); ++i)
        {
            const int x = edges[i], bar = plan->getStartBar (static_cast<int> (i));
            const bool onLoop = processor.isSongLoopOn() && bar >= from && bar < to;
            g.setColour (theme (onLoop ? C::on_key : C::ink_muted));
            g.fillRect (x, ruler.getBottom() - 8, 1, 6);
            g.drawText (juce::String (bar + 1), x + 4, ruler.getY(), 40, ruler.getHeight() - 4, juce::Justification::centredLeft);
        }
        {
            const auto x = static_cast<float> (xAt (juce::jmin (processor.getSongStart(), bars), edges, *plan));
            juce::Path flag;
            const auto y = static_cast<float> (ruler.getBottom());
            flag.addTriangle (x, y - 12.0f, x + 9.0f, y - 6.0f, x, y);
            g.setColour (theme (C::playhead));
            g.fillPath (flag);
        }

        for (size_t i = 0; i < blocks.size(); ++i)
            if (! (dragging && static_cast<int> (i) == picked))
                drawBlock (g, blocks[i], boundsOf (static_cast<int> (i), edges), static_cast<int> (i) == picked,
                           now >= 0.0 && now < bars && plan->locate (static_cast<int> (now)).block == static_cast<int> (i));

        if (dragging && hasPicked())
        {
            const int target = insertionAt (dragX, edges);
            g.setColour (theme (C::accent));
            g.fillRect (edges[static_cast<size_t> (target)] - 3, lane.getY(), 4, lane.getHeight());
            drawBlock (g, blocks[static_cast<size_t> (picked)], boundsOf (picked, edges).translated (dragX - pressX, 0), true, false);
        }
        if (now >= 0.0)
        {
            g.setColour (theme (C::playhead));
            g.fillRect (xAt (now, edges, *plan) - 1, ruler.getY(), 2, lane.getBottom() - ruler.getY());
        }

        // More song to the sides
        for (const bool right : { false, true })
        {
            if (! canScroll (right))
                continue;
            const auto r = arrowBounds (right).toFloat().reduced (1.0f);
            g.setColour (theme (C::key));
            g.fillRoundedRectangle (r, radius);
            g.setColour (theme (C::edge));
            g.drawRoundedRectangle (r, radius, 1.0f);
            const auto c = r.getCentre();
            const float d = right ? 5.0f : -5.0f;
            juce::Path arrow;
            arrow.addTriangle (c.x - d, c.y - 6.0f, c.x + d, c.y, c.x - d, c.y + 6.0f);
            g.setColour (theme (C::ink));
            g.fillPath (arrow);
        }

        g.setColour (theme (C::ink_muted));
    }

    void paintOverChildren (juce::Graphics& g) override
    {
        const auto plan = processor.getSongPlan();
        drawLcd (g, theme, barsLcd.toFloat());
        g.setColour (theme (C::lcd_ink));
        g.setFont (Theme::lcd (14.0f));
        if (hasPicked())
        {
            const int bars = plan->getBlocks()[static_cast<size_t> (picked)].bars;
            g.drawFittedText (juce::String (bars) + (bars == 1 ? " bar" : " bars"), barsLcd.reduced (3, 0), juce::Justification::centred, 1, 0.8f);
        }
    }

    void resized() override
    {
        auto r = getLocalBounds();
        ruler = r.removeFromTop (26);
        const int keyRow = juce::jlimit (38, 48, r.getHeight() / 3);
        auto keys = r.removeFromBottom (keyRow);
        r.removeFromBottom (8);
        lane = r.reduced (2, 2);
        lane = lane.withHeight (juce::jmin (lane.getHeight(), 110));
        ruler = ruler.withX (lane.getX()).withWidth (lane.getWidth());

        const bool roomy = getWidth() >= 1080;
        const int gap = 4, group = roomy ? 16 : 8;
        auto place = [&keys] (juce::Component& c, int w, int after)
        {
            c.setBounds (keys.removeFromLeft (w));
            keys.removeFromLeft (after);
        };
        place (barsLess, 40, gap);
        barsLcd = keys.removeFromLeft (64);
        keys.removeFromLeft (gap);
        place (barsMore, 40, group);
        place (tempoLess, 40, gap);
        place (tempoOwn, roomy ? 76 : 64, gap);
        place (tempoMore, 40, group);
        place (fillKey, roomy ? 72 : 56, group);
        for (size_t i = 0; i < mutes.size(); ++i)
            place (mutes[i], roomy ? 64 : 52, i + 1 < mutes.size() ? gap : group);
        const int w = juce::jmin (96, (keys.getWidth() - 2 * gap) / 3);
        place (copyKey, w, gap);
        place (deleteKey, w, gap);
        place (dryKey, w, 0);
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        if (press != Press::none || processor.isPerforming())
            return; // one finger at a time
        const auto pos = e.getPosition();
        const auto plan = processor.getSongPlan();
        if (plan->getBlocks().empty())
            return;
        source = e.source.getIndex();
        pressX = dragX = pos.x;
        dragging = false;

        for (const bool right : { false, true })
            if (canScroll (right) && arrowBounds (right).contains (pos))
            {
                scrollBy (right ? lane.getWidth() / 2 : -lane.getWidth() / 2);
                return;
            }
        const auto edges = getEdges();
        if (ruler.contains (pos))
        {
            press = Press::ruler;
            pressBar = barAt (pos.x, edges, *plan);
            return;
        }
        if (! lane.contains (pos))
            return;
        for (int i = 0; i < static_cast<int> (plan->getBlocks().size()); ++i)
            if (pos.x >= edges[static_cast<size_t> (i)] && pos.x < edges[static_cast<size_t> (i) + 1])
            {
                press = Press::block;
                picked = i;
                // Its steps are ready behind the SONG key, and ADD adds more of it.
                const int part = plan->getBlocks()[static_cast<size_t> (i)].part;
                if (processor.isPlaying())
                    processor.showPattern (part);
                else
                    processor.queuePart (part);
                refresh();
                if (onChange)
                    onChange();
                return;
            }
    }

    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (press == Press::none || e.source.getIndex() != source)
            return;
        dragX = e.getPosition().x;
        if (std::abs (dragX - pressX) > 8)
            dragging = true;
        if (dragging && press == Press::ruler)
        {
            const int bar = barAt (dragX, getEdges(), *processor.getSongPlan());
            processor.setSongLoop (true, juce::jmin (pressBar, bar), juce::jmax (pressBar, bar) + 1);
            if (onChange)
                onChange();
        }
        repaint();
    }

    void mouseUp (const juce::MouseEvent& e) override
    {
        if (press == Press::none || e.source.getIndex() != source)
            return;
        const bool moved = dragging;
        const auto was = press;
        press = Press::none;
        dragging = false;
        if (was == Press::ruler && ! moved)
            processor.setSongStart (pressBar);
        if (was == Press::block && moved && hasPicked())
        {
            auto blocks = processor.getSongPlan()->getBlocks();
            int target = juce::jmin (insertionAt (dragX, getEdges()), static_cast<int> (blocks.size()));
            if (target > picked)
                --target;
            if (target != picked)
            {
                const auto block = blocks[static_cast<size_t> (picked)];
                blocks.erase (blocks.begin() + picked);
                blocks.insert (blocks.begin() + target, block);
                picked = target;
                setBlocks (std::move (blocks));
            }
        }
        repaint();
    }

    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& wheel) override
    {
        scrollBy (juce::roundToInt (-(wheel.deltaY + wheel.deltaX) * 300.0f));
    }

private:
    enum class Press { none, ruler, block };

    bool hasPicked() const { return picked >= 0 && picked < static_cast<int> (processor.getSongPlan()->getBlocks().size()); }

    template <typename Change>
    void edit (Change change)
    {
        if (! hasPicked())
            return;
        auto blocks = processor.getSongPlan()->getBlocks();
        change (blocks[static_cast<size_t> (picked)]);
        setBlocks (std::move (blocks));
    }

    void setBlocks (std::vector<chanticleer::SongBlock> blocks)
    {
        processor.setSongBlocks (std::move (blocks));
        processor.commitEdit();
        scrollBy (0);
        refresh();
        if (onChange)
            onChange();
    }

    // One more or one fewer time through the block's pattern.
    void changeBars (int direction)
    {
        edit ([this, direction] (auto& b)
        {
            const int perBar = processor.getStepsPerBar();
            const int once = juce::jmax (1, (processor.getPattern (b.part).getLength() + perBar - 1) / perBar);
            if (direction > 0)
                b.bars = juce::jmin (chanticleer::SongBlock::maxBars, (b.bars / once + 1) * once);
            else
                b.bars = b.bars > once ? ((b.bars - 1) / once) * once : juce::jmax (1, b.bars - 1);
        });
    }

    void changeTempo (double by)
    {
        edit ([this, by] (auto& b) { b.tempo = juce::jlimit (40.0, 240.0, std::round (b.tempo > 0.0 ? b.tempo : processor.getTempo()) + by); });
    }

    void message (juce::Graphics& g, const juce::String& text) const
    {
        g.setColour (theme (C::ink));
        g.setFont (Theme::body (16.0f));
        g.drawFittedText (text, lane.reduced (12, 0), juce::Justification::centred, 2, 0.9f);
    }

    // The left side of every block, and the right side of the last. As wide as its bars
    // when the song fits, but never too narrow for a finger.
    std::vector<int> getEdges() const
    {
        const auto plan = processor.getSongPlan();
        const auto& blocks = plan->getBlocks();
        const double perBar = juce::jmin (48.0, static_cast<double> (lane.getWidth()) / juce::jmax (1, plan->getNumBars()));
        std::vector<int> edges { lane.getX() - scroll };
        for (const auto& b : blocks)
            edges.push_back (edges.back() + juce::jmax (60, static_cast<int> (b.bars * perBar)));
        return edges;
    }

    juce::Rectangle<int> boundsOf (int i, const std::vector<int>& edges) const
    {
        const int x = edges[static_cast<size_t> (i)];
        return { x, lane.getY(), edges[static_cast<size_t> (i) + 1] - x - 3, lane.getHeight() };
    }

    int xAt (double bar, const std::vector<int>& edges, const chanticleer::SongPlan& plan) const
    {
        if (bar >= plan.getNumBars())
            return edges.back() - 2;
        const auto place = plan.locate (static_cast<int> (bar));
        const auto i = static_cast<size_t> (place.block);
        const double part = (place.barInBlock + bar - std::floor (bar)) / plan.getBlocks()[i].bars;
        return edges[i] + static_cast<int> (part * (edges[i + 1] - edges[i]));
    }

    int barAt (int x, const std::vector<int>& edges, const chanticleer::SongPlan& plan) const
    {
        for (size_t i = 0; i + 1 < edges.size(); ++i)
            if (x < edges[i + 1])
            {
                const int bars = plan.getBlocks()[i].bars;
                const int inside = static_cast<int> (static_cast<double> (juce::jmax (0, x - edges[i])) * bars / (edges[i + 1] - edges[i]));
                return plan.getStartBar (static_cast<int> (i)) + juce::jmin (bars - 1, inside);
            }
        return plan.getNumBars() - 1;
    }

    int insertionAt (int x, const std::vector<int>& edges) const
    {
        int at = 0;
        while (at + 1 < static_cast<int> (edges.size()) && x > (edges[static_cast<size_t> (at)] + edges[static_cast<size_t> (at) + 1]) / 2)
            ++at;
        return at;
    }

    int contentWidth() const
    {
        const auto edges = getEdges();
        return edges.back() - edges.front();
    }
    bool canScroll (bool right) const { return right ? scroll < contentWidth() - lane.getWidth() : scroll > 0; }
    juce::Rectangle<int> arrowBounds (bool right) const
    {
        const auto r = ruler.withTrimmedBottom (2);
        return right ? r.withLeft (r.getRight() - 48) : r.withWidth (48);
    }
    void scrollBy (int by)
    {
        scroll = juce::jlimit (0, juce::jmax (0, contentWidth() - lane.getWidth()), scroll + by);
        repaint();
    }
    void reveal (int block)
    {
        const auto r = boundsOf (block, getEdges());
        if (r.getX() < lane.getX())
            scrollBy (r.getX() - lane.getX());
        else if (r.getRight() > lane.getRight())
            scrollBy (r.getRight() - lane.getRight() + 4);
    }

    void drawBlock (juce::Graphics& g, const chanticleer::SongBlock& b, juce::Rectangle<int> bounds, bool isPicked, bool isPlaying) const
    {
        const auto r = bounds.toFloat().reduced (0.5f);
        const float radius = static_cast<float> (design::radius_sm);
        g.setColour (theme (isPicked ? C::select : C::key));
        g.fillRoundedRectangle (r, radius);
        g.setColour (theme (isPicked ? C::ink : C::edge));
        g.drawRoundedRectangle (r, radius, isPicked ? 2.0f : 1.0f);

        juce::Graphics::ScopedSaveState clip (g);
        g.reduceClipRegion (bounds);
        auto text = bounds.reduced (7, 5);
        if (isPlaying)
        {
            g.setColour (theme (C::accent));
            g.fillEllipse (static_cast<float> (text.getRight() - 8), static_cast<float> (text.getY()), 8.0f, 8.0f);
        }
        g.setColour (theme (C::ink));
        g.setFont (Theme::label (14.0f, true));
        g.drawFittedText (getPartName ? getPartName (b.part).toUpperCase() : juce::String(), text.removeFromTop (18), juce::Justification::centredLeft, 1, 0.7f);

        // What else happens in it.
        juce::String info;
        info << b.bars << (b.bars == 1 ? " bar" : " bars");
        juce::StringArray extras;
        if (b.fillAtEnd || ! b.fills.empty())
            extras.add ("fill");
        if (b.mutes != 0)
            extras.add ("mute");
        if (! b.moves.empty())
            extras.add ("live");
        if (b.tempo > 0.0)
            extras.add (juce::String (juce::roundToInt (b.tempo)));
        g.setFont (Theme::lcd (12.0f));
        g.setColour (theme (C::ink_muted));
        g.drawFittedText (info, text.removeFromTop (15), juce::Justification::centredLeft, 1, 0.8f);
        if (text.getHeight() >= 12)
            g.drawFittedText (extras.joinIntoString (" "), text.removeFromTop (30), juce::Justification::topLeft, 2, 0.8f);
    }

    void timerCallback() override
    {
        if (! isVisible())
            return;
        if (dragging && press == Press::block) // near the sides, the lane moves along
        {
            if (dragX < lane.getX() + 40)
                scrollBy (-12);
            else if (dragX > lane.getRight() - 40)
                scrollBy (12);
        }
        const double now = processor.getSongPosition();
        const bool performing = processor.isPerforming();
        if (now == lastPosition && performing == wasPerforming)
            return;
        lastPosition = now;
        wasPerforming = performing;
        if (now >= 0.0 && processor.isSongPlaying() && press == Press::none)
        {
            const auto plan = processor.getSongPlan();
            if (now < plan->getNumBars())
                if (const int x = xAt (now, getEdges(), *plan); x < lane.getX() || x > lane.getRight() - 20)
                    scrollBy (x - lane.getX() - lane.getWidth() / 10);
        }
        repaint();
    }

    ChanticleerProcessor& processor;
    const Theme& theme;
    juce::TextButton barsLess, barsMore, tempoLess, tempoMore, tempoOwn, fillKey, copyKey, deleteKey, dryKey;
    std::array<juce::TextButton, chanticleer::numDrumFamilies> mutes;
    juce::Rectangle<int> ruler, lane, barsLcd;
    Press press = Press::none;
    int source = 0, picked = -1, scroll = 0, pressX = 0, dragX = 0, pressBar = 0;
    bool dragging = false, wasPerforming = false;
    double lastPosition = -2.0;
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

    // Song mode (S6): the lane in place of the steps, and Play plays the song.
    key (songButton, "Song", [this] { showSong (! processor.isSongMode()); });
    songButton.setTitle ("Song mode");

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
    {
        key (sectionButtons[i], processor.getSectionName (static_cast<int> (i)), [this, i] { processor.queueSection (static_cast<int> (i)); updateSections(); });
        HardwareLookAndFeel::setSmallText (sectionButtons[i]);
    }
    // Its A or B variation (S5), also from the next bar.
    for (size_t v = 0; v < variationButtons.size(); ++v)
    {
        key (variationButtons[v], variationNames[v], [this, v]
        {
            processor.queuePart (processor.getQueuedPart() / PatternBank::numVariations * PatternBank::numVariations + static_cast<int> (v));
            updateSections();
        });
        variationButtons[v].setTitle (juce::String ("Variation ") + variationNames[v]);
    }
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
    key (editButton, "Edit", [this] { openPatternEditor(); });
    editButton.setTitle ("Edit pattern: length, metre, copy, clear");
    key (undoButton, "Undo", [this] { undoOrRedo (false); });
    key (redoButton, "Redo", [this] { undoOrRedo (true); });
    stepGrid = std::make_unique<StepGrid> (processor, theme);
    addAndMakeVisible (*stepGrid);
    for (size_t b = 0; b < barButtons.size(); ++b)
    {
        key (barButtons[b], juce::String (b + 1), [this, b] { stepGrid->showBar (static_cast<int> (b)); updateBars(); });
        barButtons[b].setTitle ("Bar " + juce::String (b + 1));
    }

    songLane = std::make_unique<SongLane> (processor, theme);
    songLane->getPartName = [this] (int part) { return partName (part); };
    songLane->onChange = [this] { songEdited(); };
    addChildComponent (*songLane);
    key (addButton, "Add", [this] { songLane->addBlock(); });
    addButton.setTitle ("Add the section to the song");
    key (loopButton, "Loop", [this]
    {
        // With no bars picked on the ruler yet, the whole song.
        int from = processor.getSongLoopFrom(), to = processor.getSongLoopTo();
        const int bars = processor.getSongPlan()->getNumBars();
        if (from >= juce::jmin (to, bars))
        {
            from = 0;
            to = bars;
        }
        processor.setSongLoop (! processor.isSongLoopOn(), from, to);
        songEdited();
    });
    loopButton.setTitle ("Loop bars of the song");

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
    showSong (processor.isSongMode());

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
    nameDialog = nullptr;
    patternEditor = nullptr;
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
    wasPlaying = on;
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
    const int now = processor.getPlayingPart();
    const int queued = processor.getQueuedPart();
    const int nowSection = now >= 0 ? now / PatternBank::numVariations : -1;
    const int queuedSection = queued / PatternBank::numVariations;
    for (size_t i = 0; i < sectionButtons.size(); ++i)
    {
        const int s = static_cast<int> (i);
        // On: the section playing. A tapped section blinks until its bar comes.
        // A song picks its own sections.
        const bool on = playing && now >= 0 ? (s == nowSection || (s == queuedSection && blink && ! processor.isSongPlaying())) : s == queuedSection;
        if (sectionButtons[i].getToggleState() != on)
            sectionButtons[i].setToggleState (on, juce::dontSendNotification);

        const auto name = processor.getSectionName (s);
        if (sectionButtons[i].getTitle() != name)
        {
            sectionButtons[i].setTitle (name);
            // A long name goes on two lines where it has a space or a hyphen.
            sectionButtons[i].setButtonText (name.length() <= 7 ? name : name.replace ("-", "-\n").replace (" ", "\n"));
        }
    }
    for (size_t v = 0; v < variationButtons.size(); ++v)
    {
        // For the section picked: its variation, blinking until its bar comes.
        const bool ofSong = processor.isSongPlaying() && now >= 0;
        const bool isQueued = (ofSong ? now : queued) % PatternBank::numVariations == static_cast<int> (v);
        const bool isNow = now >= 0 && nowSection == queuedSection && now % PatternBank::numVariations == static_cast<int> (v);
        const bool on = playing && now >= 0 && now != queued && ! ofSong ? (isNow || (isQueued && blink)) : isQueued;
        if (variationButtons[v].getToggleState() != on)
            variationButtons[v].setToggleState (on, juce::dontSendNotification);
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
            processor.showPattern (processor.getQueuedPart());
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
        processor.showPattern (showingFill ? processor.getQueuedPart() : PatternBank::fill);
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
    updateBars();
    if (patternEditor != nullptr)
        patternEditor->refresh();
    songLane->refresh();
    repaint (stepsPanel);
}

void ChanticleerEditor::showSong (bool on)
{
    processor.setSongMode (on);
    songButton.setToggleState (on, juce::dontSendNotification);
    stepGrid->setVisible (! on);
    editButton.setVisible (! on);
    replaceButton.setVisible (! on);
    songLane->setVisible (on);
    addButton.setVisible (on);
    loopButton.setVisible (on);
    updateBars();
    songEdited();
}

void ChanticleerEditor::songEdited()
{
    loopButton.setToggleState (processor.isSongLoopOn(), juce::dontSendNotification);
    addButton.setEnabled (! processor.isPerforming());
    updateSections();
    updateUndoKeys();
    repaint (stepsPanel);
}

juce::String ChanticleerEditor::songLength() const
{
    const auto plan = processor.getSongPlan();
    const int bars = plan->getNumBars();
    double seconds = 0.0;
    for (const auto& b : plan->getBlocks())
        seconds += b.bars * processor.getStepsPerBar() * 15.0 / (b.tempo > 0.0 ? b.tempo : processor.getTempo());
    const int whole = juce::roundToInt (seconds);
    return juce::String (bars) + (bars == 1 ? " bar" : " bars") + juce::String (juce::CharPointer_UTF8 (" \xc2\xb7 "))
         + juce::String (whole / 60) + ":" + juce::String (whole % 60).paddedLeft ('0', 2);
}

// The bar keys, only for a pattern longer than one bar.
void ChanticleerEditor::updateBars()
{
    const int bars = stepGrid->getNumBars();
    for (size_t b = 0; b < barButtons.size(); ++b)
    {
        barButtons[b].setVisible (! processor.isSongMode() && bars > 1 && static_cast<int> (b) < bars);
        barButtons[b].setToggleState (static_cast<int> (b) == stepGrid->getBar(), juce::dontSendNotification);
    }
}

void ChanticleerEditor::openPatternEditor()
{
    patternEditor = std::make_unique<PatternEditor> (processor, theme, clipboard);
    patternEditor->getName = [this] { return shownPatternName(); };
    patternEditor->onChange = [this] { patternEdited(); };
    patternEditor->onRename = [this] { renameSection(); };
    patternEditor->onClose = [this]
    {
        // Close it after this click has finished.
        juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<ChanticleerEditor> (this)]
        {
            if (safe != nullptr)
            {
                safe->patternEditor = nullptr;
                safe->grabKeyboardFocus();
            }
        });
    };
    addAndMakeVisible (*patternEditor);
    patternEditor->setBounds (getLocalBounds());
}

void ChanticleerEditor::patternEdited()
{
    updateSections();
    updateUndoKeys();
    updateBars();
    repaint();
}

void ChanticleerEditor::renameSection()
{
    const int shown = processor.getShownPattern();
    if (shown == PatternBank::fill)
        return;
    const int section = shown / PatternBank::numVariations;
    nameDialog = std::make_unique<juce::AlertWindow> ("Rename section", "Leave it empty for the usual name.", juce::MessageBoxIconType::NoIcon);
    nameDialog->setLookAndFeel (&lookAndFeel);
    nameDialog->addTextEditor ("name", processor.getSectionName (section));
    nameDialog->getTextEditor ("name")->setInputRestrictions (16);
    nameDialog->addButton ("Rename", 1, juce::KeyPress (juce::KeyPress::returnKey));
    nameDialog->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
    nameDialog->enterModalState (true, juce::ModalCallbackFunction::create ([safe = juce::Component::SafePointer<ChanticleerEditor> (this), section] (int result)
    {
        if (safe == nullptr || safe->nameDialog == nullptr)
            return;
        const auto name = safe->nameDialog->getTextEditorContents ("name");
        juce::MessageManager::callAsync ([safe] { if (safe != nullptr) safe->nameDialog = nullptr; });
        if (result != 1)
            return;
        safe->processor.setSectionName (section, name);
        safe->processor.commitEdit();
        safe->patternEdited();
    }), false);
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
    return shown == PatternBank::fill ? juce::String ("Fill") : partName (shown);
}

juce::String ChanticleerEditor::partName (int part) const
{
    return processor.getSectionName (part / PatternBank::numVariations) + " " + variationNames[part % PatternBank::numVariations];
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
    if (processor.isPlaying() != wasPlaying) // a song ends by itself
        updateTransport();
    if (processor.collectPerformance())
    {
        songLane->songOpened();
        songEdited();
    }
    for (size_t i = 0; i < muteButtons.size(); ++i) // a song moves them too
        if (const bool muted = processor.isGroupMuted (static_cast<DrumFamily> (i)); muteButtons[i].getToggleState() != muted)
            muteButtons[i].setToggleState (muted, juce::dontSendNotification);
    effectsPad->followSong();
    if (addButton.isEnabled() == processor.isPerforming())
        addButton.setEnabled (! processor.isPerforming());
    updateUndoKeys();
    updateBars();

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
    const int section = processor.getCountInBeat() * 10000 + (processor.getPlayingPattern() + 1) * 100 + processor.getShownPattern();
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
        const int playing = processor.getPlayingPart();
        info += "  " + (processor.getCountInBeat() > 0 ? "COUNT " + juce::String (processor.getCountInBeat())
                         : processor.isFillPlaying() ? juce::String ("FILL")
                                                   : partName (playing >= 0 ? playing : processor.getQueuedPart()).toUpperCase());
        g.drawFittedText (info, r, juce::Justification::centredLeft, 1, 0.9f);
    }

    const auto* kit = processor.getKit();
    drawPanel (g, theme, padsPanel, kit != nullptr ? juce::String (juce::CharPointer_UTF8 ("Pads \xc2\xb7 A3 ")) + juce::String (kit->name)
                                                   : juce::String (juce::CharPointer_UTF8 ("Pads \xc2\xb7 the factory kit could not be loaded")));
    drawPanel (g, theme, sectionsPanel, juce::CharPointer_UTF8 ("Sections \xc2\xb7 switch on the next bar"));
    drawPanel (g, theme, effectsPanel, juce::CharPointer_UTF8 ("FX \xc2\xb7 X grit \xc2\xb7 Y space"));
    drawPanel (g, theme, mutesPanel, juce::CharPointer_UTF8 ("Mute \xc2\xb7 tempo"));
    // In a small window the bar keys take the place of the title.
    const bool titleFits = ! barButtons[0].isVisible() || barButtons[0].getX() > stepsPanel.getX() + 150;
    drawPanel (g, theme, stepsPanel, processor.isSongMode() ? juce::String (juce::CharPointer_UTF8 ("Song \xc2\xb7 ")) + songLength()
                                     : titleFits ? shownPatternName() : juce::String());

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
        if (getWidth() >= 1200) // in a small window only the rooster stays, so every key fits
        {
            wordmarkBox = bar.removeFromLeft (176);
            chipBox = bar.removeFromLeft (52).withSizeKeepingCentre (52, 22);
        }
        bar.removeFromLeft (design::space_6);

        if (fullScreenButton.isVisible())
        {
            fullScreenButton.setBounds (bar.removeFromRight (116));
            bar.removeFromRight (design::space_2);
        }
        clickButton.setBounds (bar.removeFromRight (108));
        bar.removeFromRight (design::space_4);
        tempoUp.setBounds (bar.removeFromRight (44));
        bar.removeFromRight (design::space_1);
        lcdBox = bar.removeFromRight (juce::jlimit (200, 260, bar.getWidth() - 340)).expanded (0, 2);
        bar.removeFromRight (design::space_1);
        tempoDown.setBounds (bar.removeFromRight (44));
        bar.removeFromRight (design::space_2);
        songButton.setBounds (bar.removeFromRight (72));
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
    if (patternEditor != nullptr)
        patternEditor->setBounds (getLocalBounds());

    area = area.reduced (m);

    // Upper half: pads on the left; sections, effects and mutes on the right.
    const int topH = juce::jlimit (260, 380, area.getHeight() * 52 / 100);
    auto top = area.removeFromTop (topH);
    area.removeFromTop (m);
    stepsPanel = area;

    padsPanel = top.removeFromLeft (top.getWidth() * (getWidth() >= 1120 ? 38 : 33) / 100);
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
        const int gap = getWidth() >= 1120 ? 6 : 4;
        const int group = design::space_3;
        fillButton->setBounds (row.removeFromRight (getWidth() >= 1120 ? 84 : 76));
        row.removeFromRight (group);
        for (size_t v = variationButtons.size(); v-- > 0;)
        {
            variationButtons[v].setBounds (row.removeFromRight (44));
            row.removeFromRight (v > 0 ? gap : group);
        }
        const int n = static_cast<int> (sectionButtons.size());
        const int w = (row.getWidth() - (n - 1) * gap) / n;
        for (auto& b : sectionButtons)
        {
            b.setBounds (row.removeFromLeft (w));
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
        editButton.setBounds (titleRow.removeFromRight (roomy ? 88 : 72));
        addButton.setBounds (editButton.getBounds());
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
        loopButton.setBounds (replaceButton.getBounds());
        titleRow.removeFromRight (gap);
        redoButton.setBounds (titleRow.removeFromRight (roomy ? 76 : 60));
        titleRow.removeFromRight (design::space_2);
        undoButton.setBounds (titleRow.removeFromRight (roomy ? 76 : 60));
        titleRow.removeFromRight (gap - 4);
        for (size_t b = barButtons.size(); b-- > 0;)
        {
            barButtons[b].setBounds (titleRow.removeFromRight (40));
            titleRow.removeFromRight (1);
        }
        stepGrid->setBounds (stepsPanel.reduced (m, 0).withTrimmedTop (keyH + 8).withTrimmedBottom (m - 4));
        songLane->setBounds (stepGrid->getBounds());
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
    patternEditor = nullptr;
    songLine.clear();
    blinkCount = 0;
    songLane->songOpened();
    showSong (processor.isSongMode());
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