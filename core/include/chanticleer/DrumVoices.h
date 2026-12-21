#pragma once

// Plays a DrumKit: up to 32 sounds at once, cycling through each pad's round
// robins, with choke groups (a closed hat cuts an open hat).
//
// Real-time safe (CLAUDE.md rule 4): trigger() and process() never allocate,
// lock, log or touch files. The kit must outlive this object and stay unchanged
// while it plays.

#include "chanticleer/DrumKit.h"

#include <array>
#include <vector>

namespace chanticleer
{

class DrumVoices
{
public:
    static constexpr int maxVoices = 32;

    // Message thread, before playback. Pass nullptr for no kit (silence).
    void setKit (const DrumKit* newKit, double hostSampleRate) noexcept;

    void trigger (int pad, float velocity) noexcept;
    void stopAll() noexcept;

    // Adds the playing sounds into a mono buffer.
    void process (float* output, int numSamples) noexcept;

    int getActiveVoiceCount() const noexcept;

    // Loudness for a hit: velocity 1 is full level; quiet hits fall off gently.
    static float velocityToGain (float velocity) noexcept;

private:
    struct Voice
    {
        const std::vector<float>* sample = nullptr;
        double position = 0.0;
        float gain = 0.0f;
        int pad = -1;
        int chokeGroup = -1;
        int fadeLeft = 0;           // > 0 while choking: fading out
        unsigned long startOrder = 0;
    };

    const DrumKit* kit = nullptr;
    double step = 1.0;              // kit sample rate / host sample rate
    int chokeFadeSamples = 240;
    std::array<Voice, maxVoices> voices {};
    std::vector<int> nextVariation; // sized in setKit (message thread)
    unsigned long hitCounter = 0;
};

} // namespace chanticleer
