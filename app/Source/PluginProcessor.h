#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include "chanticleer/ClickGenerator.h"
#include "chanticleer/DrumKit.h"
#include "chanticleer/DrumVoices.h"
#include "chanticleer/EditHistory.h"
#include "chanticleer/PadLayout.h"
#include "chanticleer/PlayEffects.h"
#include "chanticleer/PerformanceRecorder.h"
#include "chanticleer/SafetyLimiter.h"
#include "chanticleer/SongPlan.h"
#include "chanticleer/StepSequencer.h"
#include "chanticleer/TriggerQueue.h"

#include <atomic>
#include <memory>
#include <utility>
#include <vector>

// The audio side shared by the standalone app and the VST3 plugin.
// Plays the factory kit (from pad taps and MIDI notes) and a metronome click.
class ChanticleerProcessor final : public juce::AudioProcessor
{
public:
    ChanticleerProcessor(); // plays the factory kit
    explicit ChanticleerProcessor (std::unique_ptr<chanticleer::DrumKit> kitToPlay);

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "Chanticleer"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 3.0; } // the reverb's tail

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    // The whole state as a project (S9): a DAW saves it in its own project, and the
    // standalone app keeps it in its settings so it reopens exactly as it was left.
    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    // Songs (S9, P5): JSON files with a format version, so old songs always open.
    // Message thread only. See docs/project-format.md.
    static constexpr int projectFormatVersion = 3;
    static constexpr const char* songFileExtension = ".chanticleer";
    juce::var getSong() const;                         // patterns, tempo, swing
    juce::Result setSong (const juce::var& song);      // leaves everything as it was if it fails
    juce::Result saveSong (const juce::File& file);
    juce::Result loadSong (const juce::File& file);
    void newSong();
    juce::File getSongFile() const;                    // none until saved or opened
    juce::String getSongName() const;
    bool hasUnsavedChanges() const;

    // Undo and redo (S8), for steps, tempo and swing. Message thread. Call commitEdit
    // once an edit is finished (the finger lifts); an edit nobody committed is picked
    // up by the next commit or undo. A new, opened or restored song starts over.
    using EditKind = chanticleer::EditHistory::Kind;
    void commitEdit (EditKind kind = EditKind::steps);
    bool canUndo() const;
    bool canRedo() const;
    void undo();
    void redo();

    // Where named songs live: "Chanticleer data\Songs" next to the .exe. Set by the
    // standalone app only; a plugin's songs live in the DAW's project instead.
    void setSongsFolder (const juce::File& folder);
    juce::File getSongsFolder() const { return songsFolder; }

    // The safety limiter on the output (always on in the app; off only to compare in tests).
    void setLimiterOn (bool on) noexcept { limiterOn.store (on); }

    // Counts the times a saved state was restored (by a DAW), so an open window can refresh.
    int getStateRestores() const noexcept { return stateRestores.load(); }

    // Light, dark or system (0, 1, 2), kept with the state.
    int getAppearance() const noexcept { return appearance.load(); }
    void setAppearance (int a) noexcept { appearance.store (juce::jlimit (0, 2, a)); }

    // Called from the window (message thread); read by the audio thread.
    void setClickRunning (bool shouldRun) noexcept { clickRunning.store (shouldRun); clickOnForRecording = false; }
    bool isClickRunning() const noexcept { return clickRunning.load(); }

    // The loaded kit (nullptr if it failed to load). Read-only after construction.
    const chanticleer::DrumKit* getKit() const noexcept { return kit.get(); }

    // Message thread: play a pad now. Velocity 0 to 1.
    void playPad (int pad, float velocity) noexcept { padHits.push ({ pad, velocity, juce::Time::getMillisecondCounterHiRes() }); }

    // Step patterns (v0.1 step 4). Pattern pads are the 16 slots of PadLayout.h.
    // The pattern shown in the window: one of the sections or the fill (v0.1 step 5).
    chanticleer::StepPattern& getPattern() noexcept { return getPattern (shownPattern.load()); }
    chanticleer::StepPattern& getPattern (int index) noexcept
    {
        return bank.patterns[static_cast<size_t> (juce::jlimit (0, chanticleer::PatternBank::fill, index))];
    }
    int getShownPattern() const noexcept { return shownPattern.load(); }
    void showPattern (int index) noexcept { shownPattern.store (juce::jlimit (0, chanticleer::PatternBank::fill, index)); }

    // Sections (L2, S5): the part picked (a section's A or B) starts on the next bar line,
    // or at once when stopped. Each section remembers which variation was used last.
    void queuePart (int part) noexcept
    {
        part = juce::jlimit (0, chanticleer::PatternBank::numParts - 1, part);
        bank.queuedPart.store (part);
        variations[static_cast<size_t> (part / chanticleer::PatternBank::numVariations)].store (part % chanticleer::PatternBank::numVariations);
        showPattern (part);
    }
    void queueSection (int section) noexcept
    {
        section = juce::jlimit (0, chanticleer::PatternBank::numSections - 1, section);
        queuePart (section * chanticleer::PatternBank::numVariations + variations[static_cast<size_t> (section)].load());
    }
    juce::String getSectionName (int section) const;
    void setSectionName (int section, const juce::String& name); // an empty name goes back to the usual one

    // Metre of the whole song (S4), into chanticleer::metres. Patterns keep their number of bars.
    int getMetre() const noexcept { return bank.metre.load(); }
    void setMetre (int metre) noexcept;
    int getStepsPerBar() const noexcept { return chanticleer::metres[static_cast<size_t> (getMetre())].stepsPerBar; }
    int getMaxSteps() const noexcept { return juce::jmin (chanticleer::StepPattern::maxSteps, maxBars * getStepsPerBar()); }
    static constexpr int maxBars = 4;

    int getQueuedPart() const noexcept { return bank.queuedPart.load(); }
    int getPlayingPart() const noexcept { return playingPart.load(); } // -1 when stopped
    int getPlayingPattern() const noexcept { return isFillPlaying() ? chanticleer::PatternBank::fill : getPlayingPart(); }
    void setFillHeld (bool held) noexcept
    {
        if (held)
            bank.fillTapped.store (true);
        bank.fillHeld.store (held);
    }
    bool isFillHeld() const noexcept { return bank.fillHeld.load(); }
    bool isFillPlaying() const noexcept { return fillPlaying.load(); }

    // Mutes (L5): one per drum group; a muted group's pattern steps stay silent.
    void setGroupMuted (chanticleer::DrumFamily group, bool muted) noexcept
    {
        const auto bit = static_cast<unsigned> (1u << static_cast<unsigned> (group));
        if (muted) mutedGroups.fetch_or (bit); else mutedGroups.fetch_and (~bit);
    }
    bool isGroupMuted (chanticleer::DrumFamily group) const noexcept
    {
        return (mutedGroups.load() & (1u << static_cast<unsigned> (group))) != 0;
    }

    // Effects pad (L4): space and grit, 0 to 1 each; both 0 when the finger lifts.
    chanticleer::PlayEffects& getEffects() noexcept { return effects; }
    void setPlaying (bool shouldPlay) noexcept
    {
        if (! shouldPlay)
            setRecording (false);
        playing.store (shouldPlay);
    }
    bool isPlaying() const noexcept { return playing.load(); }
    void setTempo (double bpm) noexcept { tempo.store (juce::jlimit (40.0, 240.0, bpm)); }
    double getTempo() const noexcept { return tempo.load(); }
    void setSwing (double amount) noexcept { swing.store (juce::jlimit (0.5, 0.75, amount)); }
    double getSwing() const noexcept { return swing.load(); }
    // Live recording (S7, L3). From stop, recording starts with a one-bar count-in; while
    // playing it starts at once. Pads, computer keys and MIDI notes go into the pattern that
    // is playing. The metronome comes on for the recording, unless it was on already.
    void setRecording (bool shouldRecord) noexcept;
    bool isRecording() const noexcept { return recording.load(); }
    bool isRecordingActive() const noexcept { return recordingActive.load(); } // the audio side is still writing
    int getCountInBeat() const noexcept { return countInBeat.load(); }         // 4 to 1, or 0
    void setReplace (bool on) noexcept { replace.store (on); }                 // off: overdub
    bool isReplace() const noexcept { return replace.load(); }
    void setQuantize (double strength) noexcept { quantize.store (juce::jlimit (0.0, 1.0, strength)); }
    double getQuantize() const noexcept { return quantize.load(); }
    // How long after it is made a sound is heard: a player follows what is heard.
    void setOutputLatency (int samples) noexcept { outputLatency.store (juce::jmax (0, samples)); }

    // Song mode (S6, M2). With it on, Play plays the blocks of the song from the start
    // position to the end, or round the loop, and REC records a whole live performance
    // (sections, fills, mutes, effects, pad hits) that then becomes the song. It takes
    // effect at the next Play. Message thread.
    void setSongMode (bool on) noexcept { songMode.store (on); }
    bool isSongMode() const noexcept { return songMode.load(); }
    std::shared_ptr<const chanticleer::SongPlan> getSongPlan() const;
    void setSongBlocks (std::vector<chanticleer::SongBlock> blocks); // then commitEdit()
    bool isSongPlaying() const noexcept { return songPlaying.load(); }
    double getSongPosition() const noexcept { return songPosition.load(); } // in bars, or -1
    void setSongStart (int bar) noexcept { songStart.store (juce::jmax (0, bar)); }
    int getSongStart() const noexcept { return songStart.load(); }
    void setSongLoop (bool on, int fromBar, int toBar) noexcept; // toBar is not included
    bool isSongLoopOn() const noexcept { return songLoopOn.load(); }
    int getSongLoopFrom() const noexcept { return songLoopFrom.load(); }
    int getSongLoopTo() const noexcept { return songLoopTo.load(); }
    bool isPerforming() const noexcept { return recording.load() && performanceWanted; }
    // Once a performance has ended, makes it the song, as one edit. True if it did.
    bool collectPerformance();

    // The step sounding now, or -1 when stopped.
    int getPlayingStep() const noexcept { return playingStep.load(); }

    // General MIDI drum note for a pad name, or -1.
    static int midiNoteForPad (const std::string& padName);

private:
    std::unique_ptr<chanticleer::DrumKit> kit;
    chanticleer::DrumVoices voices;
    chanticleer::TriggerQueue padHits;
    int padForNote[128];

    int kitPadForSlot[chanticleer::StepPattern::numPads];
    int slotForKitPad (int kitPad) const noexcept; // the pattern row of a kit pad, or -1

    juce::String songText() const; // the song as JSON, to spot unsaved changes

    chanticleer::SongState getEditState() const;
    void applyEditState (const chanticleer::SongState& state);
    void resetHistory();
    mutable juce::CriticalSection historyLock; // a DAW may restore a state from another thread (never the audio thread)
    chanticleer::EditHistory history;

    mutable juce::CriticalSection songLock; // guards the three below (never the audio thread)
    juce::File songFile;
    juce::String savedSongText;
    juce::File songsFolder;
    chanticleer::SafetyLimiter limiter;
    std::atomic<bool> limiterOn { true };
    std::atomic<int> stateRestores { 0 };
    juce::String songInSongsFolder; // the open song's name inside the Songs folder, kept by
                                    // name so a USB stick that changes drive letter still finds it
    std::atomic<int> appearance { 2 };

    chanticleer::PatternBank bank;
    std::array<std::atomic<int>, chanticleer::PatternBank::numSections> variations {}; // 0: A, 1: B
    mutable juce::CriticalSection namesLock; // a DAW may save or restore from another thread (never the audio thread)
    std::array<juce::String, chanticleer::PatternBank::numSections> sectionNames;
    void resetNames();

    // Song mode
    mutable juce::CriticalSection planLock; // a DAW may save or restore from another thread (never the audio thread)
    chanticleer::SongPlanSlot songPlan;
    mutable std::shared_ptr<const chanticleer::SongPlan> writtenPlan; // the blocks as last written to JSON, as a long
    mutable juce::var writtenBlocks;                                  // performance is slow to write twice a second
    juce::var songBlocksToVar() const;
    std::atomic<bool> songMode { false }, songPlaying { false }, songLoopOn { false };
    std::atomic<int> songStart { 0 }, songLoopFrom { 0 }, songLoopTo { 0 };
    std::atomic<double> songPosition { -1.0 };
    chanticleer::PerformanceRecorder performance;
    bool performanceWanted = false; // message thread: the recording under way, or just ended, is a performance
    std::atomic<bool> recordingPerformance { false }, performanceActive { false }, performanceReady { false };
    std::atomic<int> startsWanted { 0 };
    // Audio thread only
    int startsSeen = 0;
    bool playingSong = false, performing = false, songMovedMutes = false, songMovedEffects = false;
    unsigned mutesBefore = 0;
    int recordedMutes = 0;
    float recordedSpace = 0.0f, recordedGrit = 0.0f;
    int samplesSinceEffects = 0;
    void beginPlaying() noexcept;
    void endPlaying() noexcept;
    void showFirstPart();
    std::atomic<int> shownPattern { 0 }, playingPart { -1 };
    std::atomic<bool> fillPlaying { false };
    std::atomic<unsigned> mutedGroups { 0 };
    chanticleer::StepSequencer sequencer;
    std::array<chanticleer::StepSequencer::Event, chanticleer::StepSequencer::maxEventsPerBlock> stepEvents {};
    std::array<chanticleer::StepSequencer::Beat, 64> beats {};
    std::atomic<bool> playing { false };
    std::atomic<double> tempo { 120.0 }, swing { 0.5 };
    std::atomic<int> playingStep { -1 };
    std::atomic<bool> recording { false }, recordingActive { false }, replace { false }, countInWanted { false };
    std::atomic<double> quantize { 1.0 };
    std::atomic<int> outputLatency { 0 }, countInBeat { 0 };
    bool clickOnForRecording = false; // message thread: REC switched the metronome on, so it switches it off again
    bool wasPlaying = false; // audio thread only

    chanticleer::PlayEffects effects;
    std::vector<float> clickScratch, rightScratch; // sized in prepareToPlay

    chanticleer::ClickGenerator click;
    std::atomic<bool> clickRunning { false };
    bool wasRunning = false; // audio thread only

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ChanticleerProcessor)
};
