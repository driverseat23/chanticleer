#pragma once

// A playable kit: for each pad, its rendered round robins, level and choke group.
// Built once on the message thread (it allocates); the audio thread only reads it.

#include <string>
#include <vector>

namespace chanticleer
{

struct DrumPad
{
    std::string name;                           // "kick", "snare", ...
    std::vector<std::vector<float>> variations; // round robins, mono
    float gain = 1.0f;                          // from the kit's level_db
    int chokeGroup = -1;                        // pads in the same group cut each other; -1 = none
};

struct DrumKit
{
    std::string id;
    std::string name;
    double sampleRate = 48000.0;
    std::vector<DrumPad> pads;

    int findPad (const std::string& padName) const;
};

} // namespace chanticleer
