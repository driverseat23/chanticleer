#pragma once

// Step patterns (S1 to S4, first part): 16 pads x up to 64 steps, each step off
// or on with a velocity and an accent, played at a tempo with swing.
//
// StepPattern is shared by the window and the audio thread: every step is one
// atomic byte, so either side can read or change it at any time without locks.
// StepSequencer runs on the audio thread only and is real-time safe (rule 4).

#include <array>
#include <atomic>
#include <cstdint>

namespace chanticleer
{

struct Step
{
    float velocity = 0.0f; // 0 = off, otherwise 1/127 to 1
    bool accent = false;
    bool isOn() const noexcept { return velocity > 0.0f; }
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

private:
    // Bits 0-6: velocity 0-127 (0 = off). Bit 7: accent.
    std::array<std::array<std::atomic<std::uint8_t>, maxSteps>, numPads> cells {};
    std::atomic<int> length { 16 };
};

class StepSequencer
{
public:
    struct Event
    {
        int offset;     // sample position in the block
        int pad;
        float velocity; // with the accent applied
    };

    struct Beat
    {
        int offset;
        bool firstOfBar; // 4/4 bars of 16 steps for now
    };

    static constexpr int maxEventsPerBlock = 1024;
    static constexpr int stepsPerBeat = 4; // sixteenth notes

    void prepare (double sampleRate) noexcept;

    void setTempo (double bpm) noexcept;     // 40 to 240 (S4)
    void setSwing (double amount) noexcept;  // 0.5 (straight) to 0.75 (S3)
    double getTempo() const noexcept { return tempo; }
    double getSwing() const noexcept { return swing; }

    // Starts again from step 1.
    void reset() noexcept;

    // Finds the hits and beats inside the next numSamples samples, in time order.
    // Returns the number of events written (at most maxEventsPerBlock).
    int process (const StepPattern& pattern, int numSamples,
                 Event* events, Beat* beats, int& numBeats, int maxBeats) noexcept;

    // The step that is sounding now (0-based), for the window's play light.
    int getCurrentStep() const noexcept { return currentStep; }

    double getSamplesPerStep() const noexcept { return sampleRate * 60.0 / tempo / stepsPerBeat; }

    // Accents play louder: about +4 dB on top of the step's velocity (capped at full).
    static float accentedVelocity (Step s) noexcept;

private:
    double stepTime (std::int64_t step) const noexcept; // in steps, swing applied

    double sampleRate = 48000.0;
    double tempo = 120.0;
    double swing = 0.5;
    std::int64_t sampleCount = 0;  // samples since Play
    std::int64_t anchorSample = 0; // where the current tempo took over
    double anchorStep = 0.0;       // the step position at that sample
    double anchorTempo = 120.0;
    std::int64_t nextStep = 0;   // the next step to play
    int currentStep = 0;
};

} // namespace chanticleer
