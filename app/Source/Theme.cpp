#include "Theme.h"

#include "DesignAssets.h"

using design::Colour;

namespace
{
juce::Typeface::Ptr loadTypeface (const char* data, int size)
{
    return juce::Typeface::createSystemTypefaceFor (data, static_cast<size_t> (size));
}

juce::Font makeFont (const juce::Typeface::Ptr& face, float size, float letterSpacingEm)
{
    return juce::Font (juce::FontOptions (face).withPointHeight (size).withKerningFactor (letterSpacingEm));
}

} // namespace

// The fonts, shared by every open window and released when the last one closes,
// while JUCE is still running (a static object would outlive it when a DAW
// unloads the plugin, a known cause of crashes on close).
struct ThemeFaces
{
    juce::Typeface::Ptr labelSemi = loadTypeface (DesignAssets::BarlowCondensedSemiBold_ttf, DesignAssets::BarlowCondensedSemiBold_ttfSize);
    juce::Typeface::Ptr labelBold = loadTypeface (DesignAssets::BarlowCondensedBold_ttf, DesignAssets::BarlowCondensedBold_ttfSize);
    juce::Typeface::Ptr sans = loadTypeface (DesignAssets::BarlowRegular_ttf, DesignAssets::BarlowRegular_ttfSize);
    juce::Typeface::Ptr mono = loadTypeface (DesignAssets::ShareTechMonoRegular_ttf, DesignAssets::ShareTechMonoRegular_ttfSize);
};

namespace
{
juce::SharedResourcePointer<ThemeFaces> faces()
{
    // A window's Theme keeps the shared fonts alive, so this finds them.
    return {};
}
} // namespace

//==============================================================================
Theme::Theme()
{
    juce::Desktop::getInstance().addDarkModeSettingListener (this);
    update();
}

Theme::~Theme()
{
    juce::Desktop::getInstance().removeDarkModeSettingListener (this);
}

juce::Colour Theme::operator() (Colour c) const noexcept
{
    const auto i = static_cast<size_t> (c);
    return juce::Colour (dark ? design::darkColours[i] : design::lightColours[i]);
}

void Theme::setAppearance (Appearance a)
{
    appearance = a;
    update();
}

void Theme::darkModeSettingChanged()
{
    if (appearance == Appearance::system)
        update();
}

void Theme::update()
{
    dark = appearance == Appearance::dark
        || (appearance == Appearance::system && juce::Desktop::getInstance().isDarkModeActive());
    if (onChange)
        onChange();
}

juce::Font Theme::label (float size, bool bold) { return makeFont (bold ? faces()->labelBold : faces()->labelSemi, size, 0.06f); }
juce::Font Theme::silkscreen (float size) { return makeFont (faces()->labelSemi, size, 0.14f); }
juce::Font Theme::lcd (float size) { return makeFont (faces()->mono, size, 0.0f); }
juce::Font Theme::body (float size) { return makeFont (faces()->sans, size, 0.0f); }

std::unique_ptr<juce::Drawable> Theme::createMark() const
{
    return dark ? juce::Drawable::createFromImageData (DesignAssets::chanticleermarkondark_svg, DesignAssets::chanticleermarkondark_svgSize)
                : juce::Drawable::createFromImageData (DesignAssets::chanticleermark_svg, DesignAssets::chanticleermark_svgSize);
}

juce::Colour Theme::capShade (bool pad) const noexcept
{
    // key-cap: rgba(0,0,0,.18) light / .45 dark; pad-cap: .2 / .35 (tokens.json shadows).
    const float alpha = pad ? (dark ? 0.35f : 0.20f) : (dark ? 0.45f : 0.18f);
    return juce::Colours::black.withAlpha (alpha);
}

juce::Colour Theme::wellShade() const noexcept
{
    return juce::Colours::black.withAlpha (dark ? 0.40f : 0.07f);
}

//==============================================================================
HardwareLookAndFeel::HardwareLookAndFeel (const Theme& t) : theme (t)
{
    applyTheme();
}

void HardwareLookAndFeel::applyTheme()
{
    setColour (juce::Label::textColourId, theme (Colour::lcd_ink));
    setColour (juce::Label::textWhenEditingColourId, theme (Colour::lcd_ink));
    setColour (juce::Label::backgroundWhenEditingColourId, theme (Colour::lcd));
    setColour (juce::Label::outlineWhenEditingColourId, theme (Colour::accent));
    setColour (juce::TextEditor::highlightColourId, theme (Colour::accent).withAlpha (0.4f));
    setColour (juce::TextEditor::highlightedTextColourId, theme (Colour::lcd_ink));
    setColour (juce::CaretComponent::caretColourId, theme (Colour::lcd_ink));

    // Dialogs (save, messages): a panel with ink text and a recessed name field.
    setColour (juce::AlertWindow::backgroundColourId, theme (Colour::panel));
    setColour (juce::AlertWindow::textColourId, theme (Colour::ink));
    setColour (juce::AlertWindow::outlineColourId, theme (Colour::edge));
    setColour (juce::TextEditor::backgroundColourId, theme (Colour::well));
    setColour (juce::TextEditor::textColourId, theme (Colour::ink));
    setColour (juce::TextEditor::outlineColourId, theme (Colour::edge));
    setColour (juce::TextEditor::focusedOutlineColourId, theme (Colour::focus));
    setColour (juce::ScrollBar::thumbColourId, theme (Colour::edge));
}

juce::Font HardwareLookAndFeel::getAlertWindowTitleFont() { return Theme::label (20.0f, true); }
juce::Font HardwareLookAndFeel::getAlertWindowMessageFont() { return Theme::body (15.0f); }
juce::Font HardwareLookAndFeel::getAlertWindowFont() { return Theme::body (15.0f); }

void HardwareLookAndFeel::drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&, bool isHighlighted, bool isDown)
{
    const bool on = b.getToggleState();
    const bool isInst = b.getProperties().contains ("inst");

    juce::Colour fill = isInst ? juce::Colour (static_cast<juce::uint32> (static_cast<juce::int64> (b.getProperties()["inst"])))
                               : theme (isHighlighted && b.isEnabled() ? Colour::key_hover : Colour::key);
    const bool isRec = b.getProperties().contains ("rec");
    if (on)
        fill = theme (Colour::accent);
    if (on && isRec)
        fill = theme (Colour::rec_well); // armed: Key.md

    auto r = b.getLocalBounds().toFloat().reduced (0.5f);
    if (isDown)
        r = r.withTrimmedTop (2.0f); // pressed: 2 px lower and no raised edge

    const float radius = static_cast<float> (design::radius_md);
    const bool left = b.isConnectedOnLeft(), right = b.isConnectedOnRight();
    juce::Path shape;
    shape.addRoundedRectangle (r.getX(), r.getY(), r.getWidth(), r.getHeight(), radius, radius,
                               ! left, ! right, ! left, ! right);

    const float alpha = b.isEnabled() ? 1.0f : 0.4f;
    g.setColour (fill.withMultipliedAlpha (alpha));
    g.fillPath (shape);

    if (! isDown)
    {
        juce::Graphics::ScopedSaveState s (g);
        g.reduceClipRegion (r.withTop (r.getBottom() - 4.0f).toNearestInt());
        g.setColour (theme.capShade (false).withMultipliedAlpha (alpha));
        g.fillPath (shape);
    }

    g.setColour ((on && isRec ? theme (Colour::rec) : isInst || on ? theme (Colour::clip_edge) : theme (Colour::edge)).withMultipliedAlpha (alpha));
    g.strokePath (shape, juce::PathStrokeType (1.0f));
}

void HardwareLookAndFeel::drawButtonText (juce::Graphics& g, juce::TextButton& b, bool, bool isDown)
{
    const bool isRec = b.getProperties().contains ("rec");
    const bool solid = (b.getToggleState() && ! isRec) || b.getProperties().contains ("inst");
    g.setColour (theme (solid ? Colour::on_key : Colour::ink).withMultipliedAlpha (b.isEnabled() ? 1.0f : 0.4f));
    g.setFont (getTextButtonFont (b, b.getHeight()));
    auto r = b.getLocalBounds().reduced (6, 0).withTrimmedBottom (4);
    if (isDown)
        r = r.translated (0, 2);
    if (isRec)
    {
        const auto dot = r.removeFromLeft (20).toFloat().withSizeKeepingCentre (14.0f, 14.0f);
        g.setColour (theme (Colour::rec).withMultipliedAlpha (b.isEnabled() ? 1.0f : 0.4f));
        g.fillEllipse (dot);
        g.setColour (theme (Colour::ink).withMultipliedAlpha (b.isEnabled() ? 1.0f : 0.4f));
    }
    const bool small = b.getProperties().contains ("small");
    g.drawFittedText (b.getButtonText().toUpperCase(), small ? r.expanded (4, 0) : r, juce::Justification::centred, small ? 2 : 1, small ? 0.7f : 0.8f);
}

juce::Font HardwareLookAndFeel::getTextButtonFont (juce::TextButton& b, int) { return Theme::label (b.getProperties().contains ("small") ? (b.getWidth() < 50 ? 11.5f : 13.0f) : 15.0f); }

juce::Font HardwareLookAndFeel::getLabelFont (juce::Label& l) { return l.getFont(); }
