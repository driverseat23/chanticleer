#pragma once

// The Play mode effects pad (L4): one finger adds space (a reverb) as it moves up
// and grit (bit-crush and tape saturation) as it moves right. Lifting the finger
// sets both back to zero; the change is smoothed so it never clicks, and the
// reverb's tail rings out naturally instead of being cut.
//
// The window sets the amounts at any time; process() runs on the audio thread and
// is real-time safe (rule 4): all memory is set up in prepare().

#include <array>
#include <atomic>
#include <vector>

namespace chanticleer
{

class PlayEffects
{
public:
    void prepare (double sampleRate, int maxBlockSize);
    void reset() noexcept;

    // 0 to 1 each. Safe to call from any thread.
    void setSpace (float amount) noexcept;
    void setGrit (float amount) noexcept;
    float getSpace() const noexcept { return spaceTarget.load(); }
    float getGrit() const noexcept { return gritTarget.load(); }

    // Takes the mono drum mix in `in` and writes the stereo result to left and
    // right (which may be the same buffer as `in`). numSamples <= maxBlockSize.
    void process (const float* in, float* left, float* right, int numSamples) noexcept;

private:
    struct Comb
    {
        std::vector<float> buffer;
        size_t index = 0;
        float store = 0.0f;
        float process (float input, float feedback, float damp) noexcept;
    };

    struct Allpass
    {
        std::vector<float> buffer;
        size_t index = 0;
        float process (float input) noexcept;
    };

    float gritSample (float x, float grit) noexcept;

    static constexpr int numCombs = 8, numAllpasses = 4;
    std::array<std::array<Comb, numCombs>, 2> combs;
    std::array<std::array<Allpass, numAllpasses>, 2> allpasses;

    std::atomic<float> spaceTarget { 0.0f }, gritTarget { 0.0f };
    float space = 0.0f, grit = 0.0f; // smoothed, audio thread only
    float smoothing = 0.001f;

    // Grit state: sample-and-hold for the lower sample rate, and the tape's tone.
    float heldSample = 0.0f, holdCounter = 0.0f, tapeTone = 0.0f;
};

} // namespace chanticleer
