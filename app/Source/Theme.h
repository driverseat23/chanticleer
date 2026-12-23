#pragma once

// The look of the app, from the shared design system in design/ (DESIGN.md):
// colours for the light (Putty) and dark (Graphite) themes, the three font
// families, and a LookAndFeel that draws JUCE buttons as hardware keys.
//
// Appearance can be Light, Dark or System (the default). System follows the
// Windows app mode and changes live when Windows does.

#include <juce_gui_basics/juce_gui_basics.h>

#include "DesignTokens.h"

#include <functional>

struct ThemeFaces;

class Theme final : private juce::DarkModeSettingListener
{
public:
    enum class Appearance { light, dark, system };

    Theme();
    ~Theme() override;

    juce::Colour operator() (design::Colour c) const noexcept;
    bool isDark() const noexcept { return dark; }

    void setAppearance (Appearance a);
    Appearance getAppearance() const noexcept { return appearance; }

    // Called after the colours change (appearance picked, or Windows switched).
    std::function<void()> onChange;

    // Type styles from tokens.json. Sizes are CSS pixels (the em size).
    static juce::Font label (float size = 15.0f, bool bold = false); // Barlow Condensed, UPPERCASE text
    static juce::Font silkscreen (float size = 12.0f);              // labels on panels
    static juce::Font lcd (float size);                             // Share Tech Mono
    static juce::Font body (float size = 15.0f);                    // Barlow

    // The 12x12 pixel rooster, in the version for the current background.
    std::unique_ptr<juce::Drawable> createMark() const;

    // Key shading: the raised bottom edge (key-cap and pad-cap shadows).
    juce::Colour capShade (bool pad) const noexcept;
    juce::Colour wellShade() const noexcept;

private:
    void darkModeSettingChanged() override;
    void update();

    juce::SharedResourcePointer<ThemeFaces> fonts; // keeps the fonts loaded while a window is open
    Appearance appearance = Appearance::system;
    bool dark = false;
};

// Draws TextButtons as keys with a raised bottom edge (DESIGN.md, Key.md).
// A button's "inst" property (an ARGB colour) makes it an instrument key.
class HardwareLookAndFeel final : public juce::LookAndFeel_V4
{
public:
    explicit HardwareLookAndFeel (const Theme& t);

    void applyTheme(); // after the theme changes

    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool isHighlighted, bool isDown) override;
    void drawButtonText (juce::Graphics&, juce::TextButton&, bool isHighlighted, bool isDown) override;
    juce::Font getTextButtonFont (juce::TextButton&, int buttonHeight) override;
    juce::Font getLabelFont (juce::Label&) override;
    juce::Font getAlertWindowTitleFont() override;
    juce::Font getAlertWindowMessageFont() override;
    juce::Font getAlertWindowFont() override;

    static void setInstrument (juce::Button& b, juce::Colour c) { b.getProperties().set ("inst", static_cast<juce::int64> (c.getARGB())); }
    static void setSmallText (juce::Button& b) { b.getProperties().set ("small", true); } // many keys in a row: smaller text, two lines
    static void setRecordKey (juce::Button& b) { b.getProperties().set ("rec", true); } // the REC key: a red dot

private:
    const Theme& theme;
};
