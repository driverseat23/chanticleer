#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include "Theme.h"
#include "chanticleer/PadLayout.h"
#include "chanticleer/StepSequencer.h"
#include "chanticleer/TapTempo.h"

#include <array>
#include <memory>
#include <optional>

class ChanticleerProcessor;

// Play mode (v0.1 steps 3 to 5), in the design system's "Hardware" look
// (design/DESIGN.md, components/ScreenChanticleer.md): 4x4 pads, sections that
// switch on the next bar with HOLD FILL, an effects XY pad, group mutes, tap
// tempo, and the step rows of the section being shown.
class ChanticleerEditor final : public juce::AudioProcessorEditor, private juce::Timer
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
    class StepGrid;
    class EffectsPad;
    class HoldKey;
    class SongPicker;
    class PatternEditor;
    class SongLane;

    void timerCallback() override;
    void themeChanged();
    void updateTransport();
    void updateSections();
    void toggleFullScreen();
    void pressFill (bool down);
    void tapTempo();
    void undoOrRedo (bool redo);
    void updateUndoKeys();
    void updateBars();
    void showSong (bool on);       // the song lane or the steps
    void songEdited();
    juce::String songLength() const; // "24 bars, 0:48"
    void openPatternEditor();
    void patternEdited();          // after a change made in the pattern editor
    void renameSection();
    juce::String partName (int part) const; // "Verse A"
    void followRecording();
    juce::String shownPatternName() const;

    // Songs (S9): NEW, OPEN and SAVE, in the standalone app.
    void newSongPressed();
    void openSongPressed();
    void saveSongPressed();
    void writeSong (const juce::File& file);
    void openSong (const juce::File& file);
    void songChanged();                                    // after a new or opened song
    void confirmDiscard (std::function<void()> then);      // asks first if there are unsaved changes
    void showMessage (const juce::String& title, const juce::String& text);

    ChanticleerProcessor& processor;
    Theme theme;
    HardwareLookAndFeel lookAndFeel { theme };
    std::unique_ptr<juce::Drawable> mark;

    // Top bar
    std::array<juce::TextButton, 3> modeButtons;
    juce::TextButton playButton, recordButton, tempoDown, tempoUp, clickButton, songButton, fullScreenButton;
    juce::Label tempoValue;

    // Pads, sections, effects, mutes
    std::array<std::unique_ptr<TapPad>, 16> pads;
    juce::Array<int> heldKeys;          // keys down now, so held keys don't repeat
    bool fillShownByHold = false;
    bool wasDirty = false, wasPlaying = false;
    bool wasRecording = false;          // for the undo of each pass of a recording
    int lastRecordedStep = -1;
    int seenRestores = 0;
    std::array<juce::TextButton, chanticleer::PatternBank::numSections> sectionButtons;
    std::array<juce::TextButton, chanticleer::PatternBank::numVariations> variationButtons;
    std::unique_ptr<HoldKey> fillButton;
    std::unique_ptr<EffectsPad> effectsPad;
    juce::TextButton latchButton;
    std::array<juce::TextButton, chanticleer::numDrumFamilies> muteButtons;
    juce::TextButton tapButton;
    chanticleer::TapTempo tapTempoCounter;

    // Steps
    juce::TextButton swingDown, swingUp, editButton, undoButton, redoButton;
    juce::TextButton quantizeDown, quantizeUp, replaceButton;
    juce::Label swingValue, quantizeValue;
    std::unique_ptr<StepGrid> stepGrid;
    std::unique_ptr<SongLane> songLane;
    juce::TextButton addButton, loopButton; // in the song lane, in place of EDIT and REPLACE
    std::array<juce::TextButton, 4> barButtons; // the bars of a longer pattern
    std::unique_ptr<PatternEditor> patternEditor;
    std::unique_ptr<juce::AlertWindow> nameDialog;
    std::optional<chanticleer::PatternData> clipboard;

    // Footer
    std::array<juce::TextButton, 3> appearanceButtons;
    juce::TextButton newSongButton, openSongButton, saveSongButton;
    juce::Rectangle<int> songBox, statusBox;
    juce::String songLine;
    std::unique_ptr<juce::AlertWindow> saveDialog;
    std::unique_ptr<SongPicker> songPicker;

    // Areas painted by the editor itself.
    juce::Rectangle<int> header, lcdBox, padsPanel, sectionsPanel, effectsPanel, mutesPanel, stepsPanel, footer;
    juce::Rectangle<int> wordmarkBox, chipBox, markBox, swingLcdBox, quantizeLcdBox;
    bool blink = false;
    int blinkCount = 0, lastLcdState = -2;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ChanticleerEditor)
};
