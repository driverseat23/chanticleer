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
        check (kit != nullptr && kit->pads.size() == 5, "kit A3 loads with five pads");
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

    // Mutes (L5): a muted group's steps stay silent; the others still play.
    {
        ChanticleerProcessor processor;
        processor.prepareToPlay (48000.0, 480);
        juce::AudioBuffer<float> buffer (2, 480);
        processor.getPattern().set (12, 0, { 1.0f, false }); // kick on step 1
        processor.getPattern().set (13, 4, { 1.0f, false }); // snare on step 5
        processor.setTempo (120.0);
        processor.setGroupMuted (chanticleer::DrumFamily::kicksAndToms, true);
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

    if (failures == 0)
        std::printf ("All processor tests passed.\n");

    return failures == 0 ? 0 : 1;
}
