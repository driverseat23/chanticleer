#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "KitLoader.h"

ChanticleerProcessor::ChanticleerProcessor()
    : ChanticleerProcessor (loadFactoryKit())
{
}

ChanticleerProcessor::ChanticleerProcessor (std::unique_ptr<chanticleer::DrumKit> kitToPlay)
    : AudioProcessor (BusesProperties().withOutput ("Main", juce::AudioChannelSet::stereo(), true)),
      kit (std::move (kitToPlay))
{
    // The click is a metronome now: it starts off, and the window switches it on.
    clickRunning.store (false);

    std::fill (std::begin (padForNote), std::end (padForNote), -1);
    std::fill (std::begin (kitPadForSlot), std::end (kitPadForSlot), -1);
    if (kit != nullptr)
    {
        for (size_t i = 0; i < kit->pads.size(); ++i)
            if (const int note = midiNoteForPad (kit->pads[i].name); note >= 0)
                padForNote[note] = static_cast<int> (i);

        for (size_t s = 0; s < chanticleer::padSlots.size(); ++s)
            kitPadForSlot[s] = kit->findPad (std::string (chanticleer::padSlots[s].id));
    }

    resetNames();
    // A fresh start is a new song with nothing to save yet.
    savedSongText = songText();
    resetHistory();
}

int ChanticleerProcessor::midiNoteForPad (const std::string& padName)
{
    // General MIDI drum map (X2: incoming MIDI notes play pads).
    for (const auto& slot : chanticleer::padSlots)
        if (slot.id == padName)
            return slot.midiNote;
    return -1;
}

bool ChanticleerProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto& out = layouts.getMainOutputChannelSet();
    return out == juce::AudioChannelSet::stereo() || out == juce::AudioChannelSet::mono();
}

int ChanticleerProcessor::slotForKitPad (int kitPad) const noexcept
{
    if (kitPad >= 0)
        for (int slot = 0; slot < chanticleer::StepPattern::numPads; ++slot)
            if (kitPadForSlot[slot] == kitPad)
                return slot;
    return -1;
}

juce::String ChanticleerProcessor::getSectionName (int section) const
{
    const juce::ScopedLock sl (namesLock);
    return sectionNames[static_cast<size_t> (juce::jlimit (0, chanticleer::PatternBank::numSections - 1, section))];
}

void ChanticleerProcessor::setSectionName (int section, const juce::String& name)
{
    const auto s = static_cast<size_t> (juce::jlimit (0, chanticleer::PatternBank::numSections - 1, section));
    const auto shortName = name.trim().substring (0, 16);
    const juce::ScopedLock sl (namesLock);
    sectionNames[s] = shortName.isEmpty() ? juce::String (chanticleer::PatternBank::defaultNames[s]) : shortName;
}

void ChanticleerProcessor::resetNames()
{
    for (int s = 0; s < chanticleer::PatternBank::numSections; ++s)
        setSectionName (s, {});
}

// A new or opened song starts at the first section, on its A variation.
void ChanticleerProcessor::showFirstPart()
{
    for (auto& v : variations)
        v.store (0);
    queuePart (0);
}

void ChanticleerProcessor::setMetre (int metre) noexcept
{
    metre = juce::jlimit (0, static_cast<int> (chanticleer::metres.size()) - 1, metre);
    const int oldBar = getStepsPerBar();
    bank.metre.store (metre);
    const int newBar = getStepsPerBar();
    for (auto& pattern : bank.patterns)
    {
        // Steps past the new end are kept, and come back with a longer metre.
        const int length = pattern.getLength();
        const int bars = juce::jmax (1, (length + oldBar - 1) / oldBar);
        pattern.setLength (juce::jmin (bars, getMaxSteps() / newBar) * newBar);
    }
}

void ChanticleerProcessor::setRecording (bool shouldRecord) noexcept
{
    if (shouldRecord == recording.load())
        return;
    recording.store (shouldRecord);
    if (shouldRecord)
    {
        if (! playing.load())
        {
            countInWanted.store (true);
            playing.store (true);
        }
        if (! clickRunning.load())
        {
            clickOnForRecording = true;
            clickRunning.store (true);
        }
    }
    else
    {
        countInWanted.store (false);
        if (clickOnForRecording)
            clickRunning.store (false);
        clickOnForRecording = false;
    }
}

void ChanticleerProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    const auto scratchSize = static_cast<size_t> (std::max (8192, samplesPerBlock * 2));
    clickScratch.assign (scratchSize, 0.0f);
    rightScratch.assign (scratchSize, 0.0f);
    effects.prepare (sampleRate, samplesPerBlock);
    limiter.prepare (sampleRate);
    // Audio is stopped while this runs, so everything can be reset safely.
    voices.setKit (kit.get(), sampleRate);
    sequencer.prepare (sampleRate);
    click.prepare (sampleRate);
    click.setTempo (tempo.load());
    wasRunning = false;
    wasPlaying = false;

    // Taps made while the audio was off are dropped, not all played at once later.
    chanticleer::PadHit stale;
    while (padHits.pop (stale)) {}
}

void ChanticleerProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    buffer.clear();

    const int numSamples = buffer.getNumSamples();
    if (buffer.getNumChannels() == 0 || numSamples == 0)
    {
        midi.clear();
        return;
    }

    float* out = buffer.getWritePointer (0);

    const int metreNow = bank.metre.load();
    sequencer.setMetre (metreNow);
    {
        // The metronome on its own, while stopped, counts the same way.
        const auto& metre = chanticleer::metres[static_cast<size_t> (metreNow)];
        click.setBeatsPerBar (metre.accentEvery / metre.stepsPerClick);
        click.setClicksPerBeat (chanticleer::StepSequencer::stepsPerBeat / metre.stepsPerClick);
    }

    // Transport: Play starts the pattern from step 1, with the click on its beats.
    const bool isPlayingNow = playing.load();
    if (isPlayingNow && ! wasPlaying)
        sequencer.reset (countInWanted.exchange (false) ? getStepsPerBar() : 0);
    wasPlaying = isPlayingNow;

    sequencer.setTempo (tempo.load());
    sequencer.setSwing (swing.load());
    click.setTempo (tempo.load());
    const bool isRecordingNow = isPlayingNow && recording.load();
    sequencer.setQuantize (quantize.load());
    sequencer.setRecording (isRecordingNow ? &bank : nullptr, replace.load());

    int numSteps = 0, numBeats = 0;
    if (isPlayingNow)
        numSteps = sequencer.process (bank, numSamples, stepEvents.data(), beats.data(), numBeats, static_cast<int> (beats.size()));
    const int counting = isPlayingNow ? sequencer.getCountInBeat() : 0;
    countInBeat.store (counting);
    recordingActive.store (isRecordingNow);
    playingStep.store (isPlayingNow && counting == 0 ? sequencer.getCurrentStep() : -1);
    playingPart.store (! isPlayingNow ? -1 : counting > 0 ? bank.queuedPart.load() : sequencer.getPlayingPart());
    fillPlaying.store (isPlayingNow && sequencer.isFillPlaying());
    const auto muted = mutedGroups.load();

    // Taps from the window play at the start of this block (at most 32 a block;
    // any more wait for the next one, a few milliseconds later).
    // A recorded hit is placed where the player heard the music when the finger landed:
    // earlier than now by the wait for this block and by the sound card's delay.
    const double latency = outputLatency.load();
    const double nowMs = juce::Time::getMillisecondCounterHiRes();
    chanticleer::PadHit hit;
    for (int taps = 0; taps < 32 && padHits.pop (hit); ++taps)
    {
        voices.trigger (hit.pad, hit.velocity);
        if (isRecordingNow)
        {
            const double waited = juce::jlimit (0.0, 200.0, nowMs - hit.timeMs) * getSampleRate() / 1000.0;
            sequencer.recordHit (slotForKitPad (hit.pad), hit.velocity, numSamples + waited + latency);
        }
    }

    // Note-ons are read straight from the raw bytes: getMessage() would copy long
    // messages such as SysEx onto the heap, which the audio thread must never do.
    auto isNoteOn = [] (const juce::MidiMessageMetadata& m)
    {
        return m.numBytes == 3 && (m.data[0] & 0xf0) == 0x90 && m.data[2] > 0;
    };

    // Pattern steps and MIDI notes play at their exact sample position, in time order.
    auto midiIt = midi.begin();
    int stepIndex = 0, position = 0;

    auto renderUpTo = [&] (int at)
    {
        if (at > position)
        {
            voices.process (out + position, at - position);
            position = at;
        }
    };

    for (;;)
    {
        while (midiIt != midi.end() && ! isNoteOn (*midiIt))
            ++midiIt;

        const int midiAt = midiIt != midi.end() ? juce::jlimit (0, numSamples - 1, (*midiIt).samplePosition) : numSamples;
        const int stepAt = stepIndex < numSteps ? stepEvents[static_cast<size_t> (stepIndex)].offset : numSamples;
        if (midiAt == numSamples && stepAt == numSamples)
            break;

        if (stepAt <= midiAt)
        {
            const auto& e = stepEvents[static_cast<size_t> (stepIndex++)];
            const auto family = static_cast<unsigned> (chanticleer::padSlots[static_cast<size_t> (e.pad)].family);
            if ((muted & (1u << family)) != 0)
                continue;
            renderUpTo (e.offset);
            voices.trigger (kitPadForSlot[e.pad], e.velocity);
        }
        else
        {
            const auto note = (*midiIt).data[1] & 0x7f;
            const auto velocity = static_cast<float> ((*midiIt).data[2]) / 127.0f;
            ++midiIt;
            renderUpTo (midiAt);
            voices.trigger (padForNote[note], velocity);
            if (isRecordingNow)
            {
                // The standalone app hands over MIDI notes one block after they were played.
                const int waited = wrapperType == wrapperType_Standalone ? numSamples : 0;
                sequencer.recordHit (slotForKitPad (padForNote[note]), velocity, numSamples - midiAt + waited + latency);
            }
        }
    }
    renderUpTo (numSamples);
    midi.clear();

    // Effects pad on the drums (not on the metronome), which makes them stereo.
    // Hosts keep to the block size they announced; if one ever sends more, that
    // block plays dry rather than allocating memory here.
    const bool fits = static_cast<size_t> (numSamples) <= clickScratch.size();
    const bool stereo = buffer.getNumChannels() > 1;
    float* right = stereo ? buffer.getWritePointer (1) : rightScratch.data();
    if (fits)
        effects.process (out, out, right, numSamples);
    else if (stereo)
        buffer.copyFrom (1, 0, buffer, 0, 0, numSamples);

    float* clickOut = out;
    if (fits)
    {
        clickOut = clickScratch.data();
        std::fill (clickOut, clickOut + numSamples, 0.0f);
    }

    // Metronome: on the pattern's beats while playing, free-running when stopped.
    const bool clickOn = clickRunning.load();
    if (isPlayingNow)
    {
        int at = 0;
        for (int b = 0; b < numBeats; ++b)
        {
            const auto& beat = beats[static_cast<size_t> (b)];
            click.render (clickOut + at, beat.offset - at);
            at = beat.offset;
            if (clickOn || beat.countIn) // the count-in is always heard
                click.trigger (beat.accented);
        }
        click.render (clickOut + at, numSamples - at);
        wasRunning = false;
    }
    else if (clickOn)
    {
        if (! wasRunning)
            click.reset(); // restart on beat 1 when switched on
        click.process (clickOut, numSamples);
        wasRunning = true;
    }
    else
    {
        if (wasRunning)
            click.reset(); // switched off: no rest of a click left to sound at the next Play
        wasRunning = false;
    }

    if (fits)
    {
        for (int i = 0; i < numSamples; ++i)
        {
            if (! stereo)
                out[i] = 0.5f * (out[i] + right[i]);
            out[i] += clickOut[i];
            if (stereo)
                right[i] += clickOut[i];
        }
    }
    else if (stereo)
    {
        buffer.copyFrom (1, 0, buffer, 0, 0, numSamples); // the click went into channel 0
    }

    // Last: the safety limiter, so a loud beat never clips the sound card.
    if (limiterOn.load (std::memory_order_relaxed))
        limiter.process (out, stereo ? buffer.getWritePointer (1) : nullptr, numSamples);

    for (int ch = 2; ch < buffer.getNumChannels(); ++ch)
        buffer.copyFrom (ch, 0, buffer, 0, 0, numSamples);
}

//==============================================================================
// Songs and saved state (S9). The format is described in docs/project-format.md.
namespace
{
constexpr const char* formatName = "Chanticleer song";
// The sections of a version 1 song, and where they go now.
constexpr std::array<std::pair<const char*, int>, 5> version1Sections { { { "intro", 0 }, { "verse", 1 }, { "chorus", 3 }, { "bridge", 4 }, { "outro", 6 } } };
constexpr const char* variationKeys[chanticleer::PatternBank::numVariations] = { "a", "b" };

juce::var patternToVar (const chanticleer::StepPattern& pattern)
{
    auto* obj = new juce::DynamicObject();
    obj->setProperty ("length", pattern.getLength());
    auto* steps = new juce::DynamicObject();
    for (size_t pad = 0; pad < chanticleer::padSlots.size(); ++pad)
    {
        juce::Array<juce::var> hits;
        for (int s = 0; s < chanticleer::StepPattern::maxSteps; ++s)
        {
            const auto step = pattern.get (static_cast<int> (pad), s);
            if (step.isOn())
            {
                juce::Array<juce::var> hit { s, juce::roundToInt (step.velocity * 127.0f), step.accent ? 1 : 0 };
                if (const int nudge = juce::roundToInt (step.nudge * 1000.0f); nudge != 0)
                    hit.add (nudge);
                hits.add (hit);
            }
        }
        if (! hits.isEmpty())
            steps->setProperty (juce::Identifier (juce::String (std::string (chanticleer::padSlots[pad].id))), hits);
    }
    obj->setProperty ("steps", juce::var (steps));
    return juce::var (obj);
}

// Reads one pattern into `out`; unknown pads and bad entries are skipped.
void varToPattern (const juce::var& v, chanticleer::StepPattern& out)
{
    out.clear();
    out.setLength (v.hasProperty ("length") ? static_cast<int> (v["length"]) : 16);
    const auto steps = v["steps"];
    for (size_t pad = 0; pad < chanticleer::padSlots.size(); ++pad)
    {
        const auto* hits = steps[juce::Identifier (juce::String (std::string (chanticleer::padSlots[pad].id)))].getArray();
        if (hits == nullptr)
            continue;
        for (const auto& hit : *hits)
        {
            const auto* fields = hit.getArray();
            if (fields == nullptr || fields->size() < 2)
                continue;
            const int step = static_cast<int> ((*fields)[0]);
            const int velocity = juce::jlimit (0, 127, static_cast<int> ((*fields)[1]));
            const bool accent = fields->size() > 2 && static_cast<int> ((*fields)[2]) != 0;
            const int nudge = fields->size() > 3 ? juce::jlimit (-500, 500, static_cast<int> ((*fields)[3])) : 0;
            if (velocity > 0)
                out.set (static_cast<int> (pad), step, { static_cast<float> (velocity) / 127.0f, accent, static_cast<float> (nudge) / 1000.0f });
        }
    }
}
} // namespace

juce::var ChanticleerProcessor::getSong() const
{
    auto* song = new juce::DynamicObject();
    song->setProperty ("format", formatName);
    song->setProperty ("formatVersion", projectFormatVersion);
    song->setProperty ("kit", kit != nullptr ? juce::String (kit->id) : juce::String());
    song->setProperty ("tempo", tempo.load());
    song->setProperty ("swing", swing.load());

    song->setProperty ("metre", chanticleer::metres[static_cast<size_t> (getMetre())].name);
    juce::Array<juce::var> sections;
    for (int s = 0; s < chanticleer::PatternBank::numSections; ++s)
    {
        auto* section = new juce::DynamicObject();
        section->setProperty ("name", getSectionName (s));
        for (int v = 0; v < chanticleer::PatternBank::numVariations; ++v)
            section->setProperty (variationKeys[v], patternToVar (bank.patterns[static_cast<size_t> (s * chanticleer::PatternBank::numVariations + v)]));
        sections.add (juce::var (section));
    }
    song->setProperty ("sections", sections);
    song->setProperty ("fill", patternToVar (bank.patterns[chanticleer::PatternBank::fill]));
    return juce::var (song);
}

juce::Result ChanticleerProcessor::setSong (const juce::var& song)
{
    if (song["format"].toString() != formatName)
        return juce::Result::fail ("This is not a Chanticleer song.");
    const int version = static_cast<int> (song["formatVersion"]);
    if (version < 1)
        return juce::Result::fail ("This song file is damaged: it has no format version.");
    if (version > projectFormatVersion)
        return juce::Result::fail ("This song was saved by a newer Chanticleer. Update the app to open it.");

    setRecording (false);

    // Read everything first, so a damaged file changes nothing.
    std::vector<chanticleer::StepPattern> read (chanticleer::PatternBank::numPatterns);
    resetNames();
    if (const auto* sections = song["sections"].getArray())
    {
        for (int s = 0; s < juce::jmin (chanticleer::PatternBank::numSections, sections->size()); ++s)
        {
            const auto& section = sections->getReference (s);
            setSectionName (s, section["name"].toString());
            for (int v = 0; v < chanticleer::PatternBank::numVariations; ++v)
                varToPattern (section[variationKeys[v]], read[static_cast<size_t> (s * chanticleer::PatternBank::numVariations + v)]);
        }
    }
    else
    {
        for (const auto& [key, section] : version1Sections)
            varToPattern (song["sections"][key], read[static_cast<size_t> (section * chanticleer::PatternBank::numVariations)]);
    }
    varToPattern (song["fill"], read[chanticleer::PatternBank::fill]);
    int metre = 0;
    for (size_t m = 0; m < chanticleer::metres.size(); ++m)
        if (song["metre"].toString() == chanticleer::metres[m].name)
            metre = static_cast<int> (m);
    bank.metre.store (metre);

    for (size_t p = 0; p < read.size(); ++p)
        bank.patterns[p].setData (read[p].getData());
    setTempo (song.hasProperty ("tempo") ? static_cast<double> (song["tempo"]) : 120.0);
    setSwing (song.hasProperty ("swing") ? static_cast<double> (song["swing"]) : 0.5);
    resetHistory();
    return juce::Result::ok();
}

juce::String ChanticleerProcessor::songText() const
{
    return juce::JSON::toString (getSong());
}

juce::Result ChanticleerProcessor::saveSong (const juce::File& file)
{
    const auto text = songText();
    if (! file.getParentDirectory().createDirectory().wasOk() || ! file.replaceWithText (text))
        return juce::Result::fail ("Could not write " + file.getFullPathName());

    const juce::ScopedLock sl (songLock);
    songFile = file;
    songInSongsFolder = file.isAChildOf (songsFolder) ? file.getRelativePathFrom (songsFolder) : juce::String();
    savedSongText = text;
    return juce::Result::ok();
}

juce::Result ChanticleerProcessor::loadSong (const juce::File& file)
{
    juce::var song;
    const auto parsed = juce::JSON::parse (file.loadFileAsString(), song);
    if (parsed.failed())
        return juce::Result::fail ("This song file is damaged and can't be opened.");
    const auto result = setSong (song);
    if (result.failed())
        return result;
    showFirstPart();

    const juce::ScopedLock sl (songLock);
    songFile = file;
    songInSongsFolder = file.isAChildOf (songsFolder) ? file.getRelativePathFrom (songsFolder) : juce::String();
    savedSongText = songText();
    return result;
}

void ChanticleerProcessor::newSong()
{
    setRecording (false);
    for (auto& p : bank.patterns)
    {
        p.clear();
        p.setLength (16);
    }
    setTempo (120.0);
    bank.metre.store (0);
    resetNames();
    setSwing (0.5);
    showFirstPart();
    resetHistory();

    const juce::ScopedLock sl (songLock);
    songFile = juce::File();
    songInSongsFolder.clear();
    savedSongText = songText();
}

juce::File ChanticleerProcessor::getSongFile() const
{
    const juce::ScopedLock sl (songLock);
    return songFile;
}

juce::String ChanticleerProcessor::getSongName() const
{
    const auto file = getSongFile();
    return file == juce::File() ? juce::String ("New song") : file.getFileNameWithoutExtension();
}

bool ChanticleerProcessor::hasUnsavedChanges() const
{
    const auto now = songText();
    const juce::ScopedLock sl (songLock);
    return now != savedSongText;
}

//==============================================================================
// Undo and redo (S8)
chanticleer::SongState ChanticleerProcessor::getEditState() const
{
    chanticleer::SongState state;
    for (size_t p = 0; p < bank.patterns.size(); ++p)
        state.patterns[p] = bank.patterns[p].getData();
    state.tempo = tempo.load();
    state.metre = getMetre();
    for (int s = 0; s < chanticleer::PatternBank::numSections; ++s)
        state.names[static_cast<size_t> (s)] = getSectionName (s).toStdString();
    state.swing = swing.load();
    return state;
}

void ChanticleerProcessor::applyEditState (const chanticleer::SongState& state)
{
    // Show the pattern that changes, so an undo never happens out of sight. While
    // playing it only shows: the section that is playing does not switch.
    int changed = -1;
    for (int p = 0; p <= chanticleer::PatternBank::fill; ++p)
        if (bank.patterns[static_cast<size_t> (p)].getData() != state.patterns[static_cast<size_t> (p)]
            && (changed < 0 || p == getShownPattern()))
            changed = p;

    for (size_t p = 0; p < bank.patterns.size(); ++p)
        bank.patterns[p].setData (state.patterns[p]);
    setTempo (state.tempo);
    bank.metre.store (state.metre);
    for (int s = 0; s < chanticleer::PatternBank::numSections; ++s)
        setSectionName (s, juce::String::fromUTF8 (state.names[static_cast<size_t> (s)].c_str()));
    setSwing (state.swing);

    if (changed >= 0 && changed != getShownPattern())
    {
        if (isPlaying() || changed == chanticleer::PatternBank::fill)
            showPattern (changed);
        else
            queuePart (changed);
    }
}

void ChanticleerProcessor::resetHistory()
{
    const juce::ScopedLock sl (historyLock);
    history.reset (getEditState());
}

void ChanticleerProcessor::commitEdit (EditKind kind)
{
    const juce::ScopedLock sl (historyLock);
    history.commit (getEditState(), kind, juce::Time::getMillisecondCounterHiRes() / 1000.0);
}

bool ChanticleerProcessor::canUndo() const
{
    const juce::ScopedLock sl (historyLock);
    return history.canUndo();
}

bool ChanticleerProcessor::canRedo() const
{
    const juce::ScopedLock sl (historyLock);
    return history.canRedo();
}

void ChanticleerProcessor::undo()
{
    const juce::ScopedLock sl (historyLock);
    commitEdit(); // an edit still under a finger counts too
    if (history.canUndo())
        applyEditState (history.undo());
}

void ChanticleerProcessor::redo()
{
    const juce::ScopedLock sl (historyLock);
    commitEdit();
    if (history.canRedo())
        applyEditState (history.redo());
}

//==============================================================================
void ChanticleerProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    auto state = getSong();
    if (auto* obj = state.getDynamicObject())
    {
        const juce::ScopedLock sl (songLock);
        obj->setProperty ("songFile", songFile.getFullPathName());
        if (songsFolder != juce::File() && songFile.isAChildOf (songsFolder))
            obj->setProperty ("songInSongsFolder", songFile.getRelativePathFrom (songsFolder));
        obj->setProperty ("savedSong", savedSongText);
        obj->setProperty ("appearance", appearance.load());
        obj->setProperty ("quantize", quantize.load());
        obj->setProperty ("replace", replace.load());
    }
    const auto text = juce::JSON::toString (state, true);
    dest.replaceAll (text.toRawUTF8(), text.getNumBytesAsUTF8());
}

void ChanticleerProcessor::setStateInformation (const void* data, int size)
{
    juce::var state;
    if (juce::JSON::parse (juce::String::fromUTF8 (static_cast<const char*> (data), size), state).failed())
        return;
    if (setSong (state).failed())
        return;

    if (state.hasProperty ("appearance"))
        setAppearance (static_cast<int> (state["appearance"]));
    if (state.hasProperty ("quantize"))
        setQuantize (static_cast<double> (state["quantize"]));
    if (state.hasProperty ("replace"))
        setReplace (static_cast<bool> (state["replace"]));
    const juce::ScopedLock sl (songLock);
    const auto path = state["songFile"].toString();
    songFile = juce::File::isAbsolutePath (path) ? juce::File (path) : juce::File();
    songInSongsFolder = state["songInSongsFolder"].toString();
    if (songsFolder != juce::File() && songInSongsFolder.isNotEmpty())
        songFile = songsFolder.getChildFile (songInSongsFolder);
    ++stateRestores;
    savedSongText = state.hasProperty ("savedSong") ? state["savedSong"].toString() : juce::JSON::toString (getSong());

    // Kept by an older Chanticleer: its text reads differently now, even if nothing changed.
    if (static_cast<int> (state["formatVersion"]) < projectFormatVersion && savedSongText.isNotEmpty())
    {
        const auto saved = juce::JSON::parse (savedSongText);
        if (const auto* fields = saved.getDynamicObject())
        {
            bool same = true;
            for (const auto& field : fields->getProperties())
                same = same && juce::JSON::toString (field.value) == juce::JSON::toString (state[field.name]);
            if (same)
                savedSongText = songText();
        }
    }
}

void ChanticleerProcessor::setSongsFolder (const juce::File& folder)
{
    // The standalone app restores its state before it knows where the data folder
    // is (it may be on another drive letter than last time), so the open song is
    // found again here by its name inside the Songs folder.
    const juce::ScopedLock sl (songLock);
    songsFolder = folder;
    if (songInSongsFolder.isNotEmpty())
        songFile = folder.getChildFile (songInSongsFolder);
}

juce::AudioProcessorEditor* ChanticleerProcessor::createEditor()
{
    return new ChanticleerEditor (*this);
}

// JUCE calls this to create the plugin.
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new ChanticleerProcessor();
}
