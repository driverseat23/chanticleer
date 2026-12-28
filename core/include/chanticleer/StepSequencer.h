#pragma once

// Step patterns (S1 to S4, first part): 16 pads x up to 64 steps, each step off
// or on with a velocity and an accent, played at a tempo with swing.
//
// StepPattern is shared by the window and the audio thread: every step is one
// atomic number, so either side can read or change it at any time without locks.
// StepSequencer runs on the audio thread only and is real-time safe (rule 4).

#include <array>
#include <atomic>
#include <cstdint>

namespace chanticleer
{

class SongPlan;
class PerformanceRecorder;

struct Step
{
    float velocity = 0.0f; // 0 = off, otherwise 1/127 to 1
    bool accent = false;
    float nudge = 0.0f; // early (-) or late (+), in steps, up to half a step (S2)
    bool isOn() const noexcept { return velocity > 0.0f; }
};

// A plain copy of a pattern, for undo.
struct PatternData
{
    std::array<std::array<std::uint32_t, 64>, 16> cells {}; // [pad][step], as in StepPattern
    int length = 16;

    bool operator== (const PatternData&) const = default;
};

class StepPattern
{
public:
    static constexpr int numPads = 16;
    static constexpr int maxSteps = 64;
    static constexpr float defaultVelocity = 100.0f / 127.0f;

    Step get (int pad, int step) const noexcept;
    void set (int pad, int step, Step value) noexcept;
    void clear() noexcept;

    int getLength() const noexcept { return length.load (std::memory_order_relaxed); }
    void setLength (int steps) noexcept; // 1 to 64

    PatternData getData() const noexcept;
    void setData (const PatternData& data) noexcept;

private:
    // Bits 0-6: velocity 0-127 (0 = off). Bit 7: accent. Bits 8-17: nudge in
    // thousandths of a step, plus 500 (0 to 1000).
    std::array<std::array<std::atomic<std::uint32_t>, maxSteps>, numPads> cells {};
    std::atomic<int> length { 16 };
};

// The metres of S4. Steps are always sixteenths. A bar is a row of the grid, in blocks:
// in 4/4 a block is a beat, with one click, and the bar's first is accented. In the
// others a block's first step is accented, and every step is a count, so 5/4 counts
// 1 to 5 in each block.
struct Metre
{
    const char* name;
    int stepsPerBar;
    int stepsPerBlock;
    int stepsPerClick;
    int accentEvery; // steps
};

inline constexpr std::array<Metre, 5> metres { { { "4/4", 16, 4, 4, 16 }, { "3/4", 12, 3, 1, 3 }, { "6/8", 12, 6, 1, 6 }, { "5/4", 20, 5, 1, 5 }, { "7/8", 14, 7, 1, 7 } } };

// The patterns of a song: every section has two variations, A and B (S5), and there is
// one fill. A part is one variation of one section: section x 2, plus 1 for B. The
// window picks the part to play next (L2) and holds Fill; the audio thread follows.
struct PatternBank
{
    static constexpr int numSections = 8;
    static constexpr std::array<const char*, numSections> defaultNames { "Intro", "Verse", "Pre-chorus", "Chorus", "Bridge", "Break", "Outro", "Extra" };
    static constexpr int numVariations = 2;
    static constexpr int numParts = numSections * numVariations;
    static constexpr int fill = numParts; // index of the fill pattern
    static constexpr int numPatterns = numParts + 1;

    std::array<StepPattern, numPatterns> patterns;
    std::atomic<int> queuedPart { 0 }; // switches in on the next bar
    std::atomic<int> metre { 0 };      // into metres
    std::atomic<bool> fillHeld { false };
    mutable std::atomic<bool> fillTapped { false }; // set with fillHeld, so a quick tap between two steps still counts
};

class StepSequencer
{
public:
    struct Event
    {
        int offset;     // sample position in the block
        int pad;
        float velocity; // with the accent applied

        // From a song's moves: a pad played live (never muted), a change of the mutes
        // (pad = one bit per group) or of the effects pad (velocity = space, second = grit).
        enum class Kind { step, played, mutes, effects };
        Kind kind = Kind::step;
        float second = 0.0f;
    };

    struct Beat
    {
        int offset;
        bool accented;
        bool countIn;
    };

    static constexpr int maxEventsPerBlock = 1024;
    static constexpr int stepsPerBeat = 4; // sixteenth notes

    void prepare (double sampleRate) noexcept;

    void setTempo (double bpm) noexcept;     // 40 to 240 (S4); a song block may have its own
    void setSwing (double amount) noexcept;  // 0.5 (straight) to 0.75 (S3)
    void setMetre (int index) noexcept;      // into metres (S4)
    double getTempo() const noexcept { return tempo; }
    double getSwing() const noexcept { return swing; }

    // Starts again from step 1, after countInSteps steps of beats only (the count-in).
    void reset (int countInSteps = 0) noexcept;

    // Live recording (S7). While a bank is given, recordHit() writes into it, and with
    // replace on, each old step is wiped the first time the music passes it. Null: off.
    void setRecording (PatternBank* target, bool replace) noexcept;

    // How much a recorded hit is pulled to its step: 1 = exactly on it, 0 = as played.
    void setQuantize (double strength) noexcept;

    // Call after process(): a pad was hit this many samples before the end of the block.
    // It goes to the nearest step of the pattern that was playing then. The hit was
    // already heard, so the step does not sound again until the loop comes round.
    void recordHit (int pad, float velocity, double samplesAgo) noexcept;

    // Song mode (S6). While a song is given, process (bank) plays its blocks from startBar
    // after reset(), and the sections picked live wait. Give it before each process();
    // it may be a newer one each time. Null: the sections, as before.
    void setSong (const SongPlan* plan) noexcept { song = plan; }
    void setSongStart (int bar) noexcept { songStart = bar; }
    void setSongLoop (int fromBar, int toBar) noexcept { loopFrom = fromBar; loopTo = toBar; } // equal: no loop
    bool hasSongEnded() const noexcept { return songEnded; }
    double getSongPosition() const noexcept; // in bars, or -1 before the first

    // Records a live performance: sections and fills as they play. The mutes, effects and
    // pad hits come from recordMove, called after process(). Null: off.
    void setPerformance (PerformanceRecorder* recorder) noexcept { performance = recorder; }
    void recordMove (Event::Kind kind, int number, float a, float b, double samplesAgo) noexcept;
    std::int64_t getNextStep() const noexcept { return nextStep; }

    // Blocks left in the count-in (4, 3, 2, 1 in 4/4), or 0 when it is over.
    int getCountInBeat() const noexcept;

    // Finds the hits and beats inside the next numSamples samples, in time order.
    // Returns the number of events written (at most maxEventsPerBlock).
    int process (const StepPattern& pattern, int numSamples,
                 Event* events, Beat* beats, int& numBeats, int maxBeats) noexcept;

    // The same, playing a bank: a queued section starts on the next bar line, and
    // while Fill is held the fill pattern plays in its place from the next step.
    // After Fill is let go, the section comes back on the next bar line.
    int process (const PatternBank& bank, int numSamples,
                 Event* events, Beat* beats, int& numBeats, int maxBeats) noexcept;

    int getPlayingPart() const noexcept { return playingPart; }
    bool isFillPlaying() const noexcept { return fillActive; }

    // The step that is sounding now (0-based), for the window's play light.
    int getCurrentStep() const noexcept { return currentStep; }

    double getSamplesPerStep() const noexcept { return sampleRate * 60.0 / tempo / stepsPerBeat; }

    // Accents play louder: about +4 dB on top of the step's velocity (capped at full).
    static float accentedVelocity (Step s) noexcept;

private:
    // What plays at a step, given the sections and the fill at this moment.
    struct Choice
    {
        const StepPattern* pattern;
        int index;            // in the bank
        int stepInPattern;
        int part;
        std::int64_t sectionStart;
        bool fill;
        int songBar = -1;
        std::int64_t barStart = 0;
        bool newBar = false, ended = false; // of the song
    };

    struct LateHit
    {
        double time; // in steps
        int pad;
        float velocity;
        Event::Kind kind = Event::Kind::step;
        float second = 0.0f;
    };

    void chooseFromSong (Choice& c, const PatternBank& bank, bool fillWanted) const noexcept;
    void setTempoNow (double bpm, std::int64_t sample, double step) noexcept;

    double stepTime (std::int64_t step) const noexcept; // in steps, swing applied
    std::int64_t sampleAt (double time) const noexcept; // the sample where that time falls
    Choice choose (const StepPattern* single, const PatternBank* bank, bool fillTapped) const noexcept; // for nextStep
    bool willBeWiped (const Choice& c) const noexcept;
    void wipe (const Choice& c) noexcept;
    int run (const StepPattern* single, const PatternBank* bank, int numSamples,
             Event* events, Beat* beats, int& numBeats, int maxBeats) noexcept;

    double sampleRate = 48000.0;
    double tempo = 120.0;      // in use
    double wantedTempo = 120.0; // the song's
    double blockTempo = 0.0;    // the song block's own, or 0
    double swing = 0.5;
    Metre metre = metres[0];
    std::int64_t sampleCount = 0;  // samples since Play
    std::int64_t anchorSample = 0; // where the current tempo took over
    double anchorStep = 0.0;       // the step position at that sample
    double anchorTempo = 120.0;
    std::int64_t nextStep = 0;   // the next step to play
    int currentStep = 0;
    int playingPart = 0;
    std::int64_t sectionStart = 0; // the step where the playing section began
    bool fillActive = false;

    std::uint32_t playedEarly = 0;  // pads of nextStep that already sounded, one bit each
    std::array<LateHit, 256> lateHits {}; // hits of past steps still to come
    int numLateHits = 0;

    // Song mode
    const SongPlan* song = nullptr;
    int songStart = 0, loopFrom = 0, loopTo = 0;
    int songBar = -1;               // playing now
    std::int64_t barStart = 0;      // the step where it began
    bool songEnded = false;
    int songMutes = 0;              // as last set by the song
    float songSpace = 0.0f, songGrit = 0.0f;
    PerformanceRecorder* performance = nullptr;

    // Recording
    struct PlayedStep { std::int64_t step = -1; int index = 0, stepInPattern = 0; };
    std::array<PlayedStep, 32> played {}; // where the last steps came from
    PatternBank* recordTarget = nullptr;
    bool replacing = false;
    double quantize = 1.0;
    std::array<std::uint64_t, PatternBank::numPatterns> wiped {}; // steps already wiped, one bit each
};

} // namespace chanticleer
