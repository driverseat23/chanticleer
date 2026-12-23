// Tests for the audio side of the app and plugin (ChanticleerProcessor):
// stereo and mono output, the start/stop switch, and empty blocks.

#include "PluginProcessor.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <cstdio>

namespace
{
int failures = 0;

void check (bool condition, const char* what)
{
    if (! condition)
    {
        std::printf ("FAIL: %s\n", what);
        ++failures;
    }
}

bool isSilent (const juce::AudioBuffer<float>& buffer)
{
    for (int ch = 0; ch < buffer.getNumChannels(); ++ch)
        if (buffer.getMagnitude (ch, 0, buffer.getNumSamples()) > 0.0f)
            return false;

    return true;
}
} // namespace

int main()
{
    juce::MidiBuffer midi;

    // Outside the standalone app (here, and in a music program) the click starts off.
    {
        ChanticleerProcessor processor;
        check (! processor.isClickRunning(), "plugin starts with the click off");

        processor.prepareToPlay (48000.0, 512);
        juce::AudioBuffer<float> buffer (2, 512);
        buffer.setSample (0, 10, 1.0f); // junk from the host must be cleared
        processor.processBlock (buffer, midi);
        check (isSilent (buffer), "silent while the click is off");
    }

    // Stereo: both channels carry the same click, starting on the first block.
    {
        ChanticleerProcessor processor;
        processor.prepareToPlay (48000.0, 512);
        processor.setClickRunning (true);

        juce::AudioBuffer<float> buffer (2, 512);
        processor.processBlock (buffer, midi);

        check (buffer.getMagnitude (0, 0, 512) > 0.1f, "click sounds in the first block");
        bool same = true;
        for (int i = 0; i < 512; ++i)
            same = same && buffer.getSample (0, i) == buffer.getSample (1, i);
        check (same, "left and right are identical");

        // An empty block must not crash.
        juce::AudioBuffer<float> empty (2, 0);
        processor.processBlock (empty, midi);

        // Switching off silences the next block.
        processor.setClickRunning (false);
        processor.processBlock (buffer, midi);
        check (isSilent (buffer), "silent after switching off");
    }

    // Mono output works too.
    {
        ChanticleerProcessor processor;
        juce::AudioProcessor::BusesLayout mono;
        mono.outputBuses.add (juce::AudioChannelSet::mono());
        check (processor.setBusesLayout (mono), "mono output accepted");

        processor.prepareToPlay (44100.0, 256);
        processor.setClickRunning (true);
        juce::AudioBuffer<float> buffer (1, 256);
        processor.processBlock (buffer, midi);
        check (buffer.getMagnitude (0, 0, 256) > 0.1f, "click sounds in mono");
    }

    // The factory kit A3 is packed into the app and plays from pad taps and MIDI notes.
    {
        ChanticleerProcessor processor;
        const auto* kit = processor.getKit();
        check (kit != nullptr && kit->id == "a3-grey-cathedral" && kit->pads.size() == 11, "kit A3 loads with eleven pads");
        if (kit != nullptr)
        {
            bool allFour = true;
            for (const auto& pad : kit->pads)
                allFour = allFour && pad.variations.size() == 4;
            check (allFour, "every A3 pad has four round robins");
            check (kit->pads[static_cast<size_t> (kit->findPad ("hat-open"))].chokeGroup
                       == kit->pads[static_cast<size_t> (kit->findPad ("hat-closed"))].chokeGroup
                   && kit->pads[static_cast<size_t> (kit->findPad ("hat-open"))].chokeGroup >= 0,
                   "the two hats share a choke group");
        }

        processor.prepareToPlay (48000.0, 512);
        juce::AudioBuffer<float> buffer (2, 512);

        processor.playPad (0, 1.0f);
        processor.processBlock (buffer, midi);
        check (buffer.getMagnitude (0, 0, 512) > 0.3f, "a tap on the kick pad sounds");

        processor.processBlock (buffer, midi);
        juce::MidiBuffer notes;
        notes.addEvent (juce::MidiMessage::noteOn (10, 38, 1.0f), 256);
        juce::AudioBuffer<float> quiet (2, 512);
        for (int i = 0; i < 50; ++i) processor.processBlock (quiet, midi); // let the kick die away
        processor.processBlock (buffer, notes);
        check (buffer.getMagnitude (0, 0, 250) < 0.02f && buffer.getMagnitude (0, 256, 256) > 0.3f,
               "a MIDI snare note plays at its exact position");
    }

    // A step pattern plays its pads in time once Play is pressed.
    {
        ChanticleerProcessor processor;
        processor.prepareToPlay (48000.0, 480);
        juce::AudioBuffer<float> buffer (2, 480);

        processor.getPattern().set (12, 4, { 1.0f, false }); // kick on the 5th sixteenth
        processor.setTempo (120.0);                           // 6000 samples per step
        processor.processBlock (buffer, midi);
        check (isSilent (buffer) && processor.getPlayingStep() == -1, "stopped: the pattern is silent");

        processor.setPlaying (true);
        bool silentBefore = true;
        for (int block = 0; block < 50; ++block) // 24000 samples, up to the kick
        {
            processor.processBlock (buffer, midi);
            silentBefore = silentBefore && isSilent (buffer);
        }
        check (silentBefore, "nothing plays before the kick's step");
        processor.processBlock (buffer, midi);
        check (buffer.getMagnitude (0, 0, 480) > 0.3f && processor.getPlayingStep() == 4, "the kick plays on its step");
    }

    // Taps made while the audio is off are dropped, not all played at once later;
    // and a long MIDI message (SysEx) next to a note is skipped safely.
    {
        ChanticleerProcessor processor;
        processor.prepareToPlay (48000.0, 512);
        for (int i = 0; i < 200; ++i)
            processor.playPad (0, 1.0f);
        processor.prepareToPlay (48000.0, 512); // the audio restarts
        juce::AudioBuffer<float> buffer (2, 512);
        processor.processBlock (buffer, midi);
        check (isSilent (buffer), "taps made while the audio was off are dropped");

        const juce::uint8 sysex[] = { 0x43, 0x10, 0x4c, 0x00, 0x00, 0x7e, 0x00, 0x11, 0x22, 0x33 };
        juce::MidiBuffer withSysex;
        withSysex.addEvent (juce::MidiMessage::createSysExMessage (sysex, static_cast<int> (sizeof (sysex))), 0);
        withSysex.addEvent (juce::MidiMessage::noteOn (10, 36, static_cast<juce::uint8> (120)), 100);
        buffer.clear();
        processor.processBlock (buffer, withSysex);
        check (buffer.getMagnitude (0, 0, 100) == 0.0f && buffer.getMagnitude (0, 100, 412) > 0.05f,
               "a note after a SysEx message plays on its sample, and the SysEx is skipped");
    }

    // Mutes (L5): a muted group's steps stay silent; the others still play.
    {
        ChanticleerProcessor processor;
        processor.prepareToPlay (48000.0, 480);
        juce::AudioBuffer<float> buffer (2, 480);
        processor.getPattern().set (12, 0, { 1.0f, false }); // kick on step 1
        processor.getPattern().set (13, 4, { 1.0f, false }); // snare on step 5
        processor.setTempo (120.0);
        processor.setGroupMuted (chanticleer::DrumFamily::kick, true);
        processor.setPlaying (true);

        float kickPeak = 0.0f, snarePeak = 0.0f;
        for (int block = 0; block < 100; ++block) // 2 steps' worth of blocks each 12.5
        {
            processor.processBlock (buffer, midi);
            (block < 50 ? kickPeak : snarePeak) = std::max (block < 50 ? kickPeak : snarePeak, buffer.getMagnitude (0, 0, 480));
        }
        check (kickPeak == 0.0f, "a muted kick stays silent");
        check (snarePeak > 0.1f, "the snare still plays when the kicks are muted");
    }

    // Saving (S9): a saved beat comes back exactly, in the DAW's project and as a song file.
    {
        ChanticleerProcessor original;
        check (! original.hasUnsavedChanges(), "a fresh start has nothing to save");
        original.getPattern (0).set (12, 0, { 1.0f, false });                 // intro: kick
        original.getPattern (2).set (13, 4, { 0.5f, true });                  // chorus: soft accented snare
        original.getPattern (chanticleer::PatternBank::fill).set (8, 15, { 0.3f, false });
        original.getPattern (1).setLength (12);
        original.setTempo (97.5);
        original.setSwing (0.62);
        check (original.hasUnsavedChanges(), "a change is noticed as not saved");

        auto sameAs = [] (ChanticleerProcessor& a, ChanticleerProcessor& b)
        {
            for (int p = 0; p <= chanticleer::PatternBank::fill; ++p)
            {
                if (a.getPattern (p).getLength() != b.getPattern (p).getLength())
                    return false;
                for (int pad = 0; pad < chanticleer::StepPattern::numPads; ++pad)
                    for (int s = 0; s < chanticleer::StepPattern::maxSteps; ++s)
                    {
                        const auto x = a.getPattern (p).get (pad, s), y = b.getPattern (p).get (pad, s);
                        if (x.velocity != y.velocity || x.accent != y.accent)
                            return false;
                    }
            }
            return a.getTempo() == b.getTempo() && a.getSwing() == b.getSwing();
        };

        juce::MemoryBlock state;
        original.getStateInformation (state);
        ChanticleerProcessor restored;
        restored.setStateInformation (state.getData(), static_cast<int> (state.getSize()));
        check (sameAs (original, restored), "the saved state brings back every step, tempo and swing");
        check (restored.hasUnsavedChanges(), "it still knows the beat was never saved as a song");

        const auto folder = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("chanticleer-test-songs");
        folder.deleteRecursively();
        const auto file = folder.getChildFile (juce::String ("My beat") + ChanticleerProcessor::songFileExtension);
        check (original.saveSong (file).wasOk() && ! original.hasUnsavedChanges(), "a song saves");
        check (original.getSongName() == "My beat", "the song takes the file's name");

        ChanticleerProcessor reopened;
        check (reopened.loadSong (file).wasOk() && sameAs (original, reopened), "a saved song reopens the same");
        check (! reopened.hasUnsavedChanges(), "a song just opened has nothing to save");

        // A song from a newer Chanticleer is refused, and nothing changes.
        auto newer = original.getSong();
        newer.getDynamicObject()->setProperty ("formatVersion", ChanticleerProcessor::projectFormatVersion + 1);
        newer.getDynamicObject()->setProperty ("tempo", 200.0);
        const auto newerFile = folder.getChildFile ("From the future.chanticleer");
        newerFile.replaceWithText (juce::JSON::toString (newer));
        check (reopened.loadSong (newerFile).failed() && reopened.getTempo() == 97.5, "a newer song is refused and changes nothing");

        const auto broken = folder.getChildFile ("Broken.chanticleer");
        broken.replaceWithText ("{ not a song");
        check (reopened.loadSong (broken).failed() && reopened.getSongName() == "My beat", "a damaged file is refused");

        // An older song without a fill still opens.
        auto older = original.getSong();
        older.getDynamicObject()->removeProperty ("fill");
        check (reopened.setSong (older).wasOk() && reopened.getPattern (chanticleer::PatternBank::fill).get (8, 15).velocity == 0.0f,
               "a song with parts missing still opens");

        reopened.newSong();
        check (reopened.getPattern (0).get (12, 0).velocity == 0.0f && reopened.getTempo() == 120.0 && reopened.getSongName() == "New song",
               "New starts an empty song");
        folder.deleteRecursively();
    }

    // Typing a tempo or swing and pressing Enter keeps the typed value.
    {
        juce::ScopedJuceInitialiser_GUI gui;
        ChanticleerProcessor processor;
        std::unique_ptr<juce::AudioProcessorEditor> editor (processor.createEditor());

        auto findLabel = [&editor] (const juce::String& shown) -> juce::Label*
        {
            for (auto* child : editor->getChildren())
                if (auto* label = dynamic_cast<juce::Label*> (child); label != nullptr && label->getText() == shown)
                    return label;
            return nullptr;
        };
        auto typeAndEnter = [] (juce::Label& label, const juce::String& typed)
        {
            label.showEditor();
            auto* textEditor = label.getCurrentTextEditor();
            textEditor->setText (typed, false);
            // What the text box does when Enter is pressed (it normally arrives as a message).
            static_cast<juce::Component&> (*textEditor).handleCommandMessage (0x10003001);
        };

        auto* tempoLabel = findLabel ("120.0");
        auto* swingLabel = findLabel ("50%");
        check (tempoLabel != nullptr && swingLabel != nullptr, "tempo and swing numbers are shown");
        if (tempoLabel != nullptr && swingLabel != nullptr)
        {
            typeAndEnter (*tempoLabel, "97.5");
            check (processor.getTempo() == 97.5 && tempoLabel->getText() == "97.5", "a typed tempo stays after Enter");
            typeAndEnter (*swingLabel, "62");
            check (std::abs (processor.getSwing() - 0.62) < 1e-9 && swingLabel->getText() == "62%", "a typed swing stays after Enter");
            typeAndEnter (*tempoLabel, "999");
            check (processor.getTempo() == 240.0 && tempoLabel->getText() == "240.0", "a tempo out of range goes to the nearest allowed one");
        }
        editor.reset();
    }

    // Undo and redo (S8): the window's keys bring back a cleared beat, and a new song starts over.
    {
        juce::ScopedJuceInitialiser_GUI gui;
        ChanticleerProcessor processor;
        std::unique_ptr<juce::AudioProcessorEditor> editor (processor.createEditor());

        auto findButton = [&editor] (const juce::String& text) -> juce::TextButton*
        {
            for (auto* child : editor->getChildren())
                if (auto* button = dynamic_cast<juce::TextButton*> (child); button != nullptr && button->getButtonText() == text)
                    return button;
            return nullptr;
        };
        auto* undo = findButton ("Undo");
        auto* redo = findButton ("Redo");
        auto* clear = findButton ("Clear");
        check (undo != nullptr && redo != nullptr && clear != nullptr, "the window has Undo, Redo and Clear");
        if (undo != nullptr && redo != nullptr && clear != nullptr)
        {
            check (! undo->isEnabled() && ! redo->isEnabled(), "a fresh song has nothing to undo");
            check (undo->getWidth() >= 60 && ! undo->getBounds().intersects (clear->getBounds()), "Undo has its own place");

            auto kickOn = [&processor] (int pattern) { return processor.getPattern (pattern).get (12, 0).isOn(); };
            processor.getPattern (0).set (12, 0, { 1.0f, true });
            processor.commitEdit();
            clear->onClick();
            check (! kickOn (0), "Clear empties the pattern");
            undo->onClick();
            check (kickOn (0) && processor.getPattern (0).get (12, 0).accent, "Undo brings the cleared beat back");
            check (undo->isEnabled() && redo->isEnabled(), "then both keys are lit");
            redo->onClick();
            check (! kickOn (0), "Redo clears it again");
            undo->onClick();

            // Ctrl+Z, Ctrl+Y and Ctrl+Shift+Z (the key also plays the kick, without Ctrl).
            const auto ctrl = juce::ModifierKeys::ctrlModifier;
            auto press = [&editor] (int letter, int modifiers)
            {
                editor->keyPressed (juce::KeyPress (letter, modifiers, 0));
                editor->keyStateChanged (false); // the key comes up
            };
            press ('Z', ctrl);
            check (! kickOn (0) && ! processor.canUndo(), "Ctrl+Z undoes");
            press ('Y', ctrl);
            check (kickOn (0), "Ctrl+Y redoes");
            press ('Z', ctrl);
            press ('Z', ctrl | juce::ModifierKeys::shiftModifier);
            check (kickOn (0), "Ctrl+Shift+Z redoes too");

            // An undo in another section shows that section; while playing, the music does not switch.
            processor.queueSection (2);
            processor.getPattern (2).set (12, 0, { 1.0f, false });
            processor.commitEdit();
            processor.queueSection (1);
            processor.setPlaying (true);
            undo->onClick();
            check (! kickOn (2) && processor.getShownPattern() == 2 && processor.getQueuedSection() == 1,
                   "undo while playing shows the section, without switching the music");
            processor.queueSection (1);
            processor.setPlaying (false);
            redo->onClick();
            check (kickOn (2) && processor.getShownPattern() == 2 && processor.getQueuedSection() == 2, "undo while stopped goes to the section");

            processor.setTempo (150.0);
            processor.commitEdit (ChanticleerProcessor::EditKind::tempo);
            undo->onClick();
            check (processor.getTempo() == 120.0 && kickOn (2), "a tempo change is undone on its own");

            const auto song = processor.getSong();
            processor.newSong();
            check (! processor.canUndo() && ! processor.canRedo(), "a new song starts a new history");
            check (processor.setSong (song).wasOk() && ! processor.canUndo(), "so does an opened song");
        }
        editor.reset();
    }

    // Live recording (S7): REC counts in, pads and MIDI notes land in the pattern, and
    // stopping ends it. The nudge survives saving.
    {
        ChanticleerProcessor processor;
        processor.prepareToPlay (48000.0, 480);
        juce::AudioBuffer<float> buffer (2, 480);
        auto runBlocks = [&] (int n) { for (int i = 0; i < n; ++i) processor.processBlock (buffer, midi); };

        processor.setRecording (true);
        check (processor.isPlaying() && processor.isClickRunning(), "REC starts playing, with the metronome");
        processor.processBlock (buffer, midi);
        check (buffer.getMagnitude (0, 0, 480) > 0.1f && processor.getCountInBeat() == 4 && processor.getPlayingStep() == -1, "a count-in is heard first");
        runBlocks (199); // 96000 samples: the whole count-in
        runBlocks (51);  // 24480: just past step 5
        check (processor.getCountInBeat() == 0 && processor.getPlayingStep() == 4 && processor.isRecordingActive(), "then the pattern runs");
        processor.playPad (processor.getKit()->findPad ("kick"), 0.9f);
        runBlocks (1);
        check (processor.getPattern (0).get (12, 4).isOn(), "a tapped pad is recorded on its step");

        processor.setQuantize (0.0);
        processor.setOutputLatency (960);
        juce::MidiBuffer note;
        note.addEvent (juce::MidiMessage::noteOn (10, 38, 0.5f), 0);
        runBlocks (48); // up to sample 48000, step 9
        processor.processBlock (buffer, note);
        const auto snare = processor.getPattern (0).get (13, 8);
        check (snare.isOn() && std::abs (snare.nudge + 0.16f) < 0.002f, "a MIDI note is recorded where it was heard");

        ChanticleerProcessor reopened;
        check (reopened.setSong (processor.getSong()).wasOk()
               && std::abs (reopened.getPattern (0).get (13, 8).nudge - snare.nudge) < 1e-6f, "a song keeps the played timing");

        processor.setPlaying (false);
        runBlocks (1);
        check (! processor.isRecording() && ! processor.isRecordingActive() && ! processor.isClickRunning(), "Stop ends the recording and its metronome");
        const auto before = processor.getSong();
        processor.setPlaying (true);
        processor.playPad (0, 1.0f);
        runBlocks (20);
        check (juce::JSON::toString (before) == juce::JSON::toString (processor.getSong()), "playing along without REC changes nothing");

        processor.setClickRunning (true);
        processor.setRecording (true);
        runBlocks (1);
        check (processor.getCountInBeat() == 0 && processor.isRecordingActive(), "REC while playing starts at once");
        processor.setRecording (false);
        check (processor.isPlaying() && processor.isClickRunning(), "REC again keeps the music and your metronome");
    }

    // A song made with another kit keeps its steps, even for pads this kit has no sound for.
    {
        ChanticleerProcessor processor;
        check (processor.getKit() != nullptr && processor.getKit()->findPad ("rim") < 0, "kit A3 has no rim");
        processor.getPattern (0).set (14, 4, { 0.7f, true });
        const auto song = processor.getSong();
        ChanticleerProcessor reopened;
        check (reopened.setSong (song).wasOk(), "a song with rim steps opens");
        const auto rim = reopened.getPattern (0).get (14, 4);
        check (rim.isOn() && rim.accent && juce::JSON::toString (reopened.getSong()) == juce::JSON::toString (song), "its rim steps are kept");

        reopened.prepareToPlay (48000.0, 480);
        reopened.setPlaying (true);
        juce::AudioBuffer<float> buffer (2, 480);
        bool silent = true;
        for (int block = 0; block < 200; ++block)
        {
            reopened.processBlock (buffer, midi);
            silent = silent && isSilent (buffer);
        }
        check (silent, "and they play as silence");
    }

    // Every key fits in the window at its smallest and at a laptop's size.
    {
        juce::ScopedJuceInitialiser_GUI gui;
        ChanticleerProcessor processor;
        std::unique_ptr<juce::AudioProcessorEditor> editor (processor.createEditor());
        for (const auto size : { juce::Point<int> (960, 600), juce::Point<int> (1240, 660), juce::Point<int> (1366, 768) })
        {
            editor->setSize (size.x, size.y);
            bool fits = true;
            for (auto* a : editor->getChildren())
            {
                if (! a->isVisible() || dynamic_cast<juce::TextButton*> (a) == nullptr)
                    continue;
                fits = fits && a->getWidth() >= 40 && a->getHeight() >= 28 && editor->getLocalBounds().contains (a->getBounds());
                for (auto* b : editor->getChildren())
                    if (a != b && b->isVisible() && dynamic_cast<juce::TextButton*> (b) != nullptr && a->getBounds().intersects (b->getBounds()))
                    {
                        std::printf ("  %s overlaps %s at %d\n", dynamic_cast<juce::TextButton*> (a)->getButtonText().toRawUTF8(),
                                     dynamic_cast<juce::TextButton*> (b)->getButtonText().toRawUTF8(), size.x);
                        fits = false;
                    }
            }
            check (fits, "every key has its own place in the window");
        }
    }

    if (failures == 0)
        std::printf ("All processor tests passed.\n");

    return failures == 0 ? 0 : 1;
}
