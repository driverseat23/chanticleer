#pragma once

// The 16 pad slots of every kit (E1), in the Play mode 4x4 order from the
// screen sketch: top row first. A kit fills the slots it has sounds for.

#include <array>
#include <string_view>

namespace chanticleer
{

// The drum groups: they set a pad's colour (the design system's inst-* colours,
// shared with Henhouse) and which Play mode mute key silences it (L5).
enum class DrumFamily { kick, snare, cymbal, percussion };
inline constexpr int numDrumFamilies = 4;

struct PadSlot
{
    std::string_view id;          // pad name used in kit.json
    std::string_view displayName;
    DrumFamily family;
    char key;                     // computer-keyboard key (U5)
    int midiNote;                 // General MIDI drum note (X3)
};

inline constexpr std::array<PadSlot, 16> padSlots { {
    { "crash",      "Crash",      DrumFamily::cymbal,         '1', 49 },
    { "ride",       "Ride",       DrumFamily::cymbal,         '2', 51 },
    { "tambourine", "Tambourine", DrumFamily::percussion,     '3', 54 },
    { "shaker",     "Shaker",     DrumFamily::percussion,     '4', 70 },
    { "tom-1",      "Tom 1",      DrumFamily::percussion,     'Q', 48 },
    { "tom-2",      "Tom 2",      DrumFamily::percussion,     'W', 47 },
    { "tom-3",      "Tom 3",      DrumFamily::percussion,     'E', 45 },
    { "tom-floor",  "Floor tom",  DrumFamily::percussion,     'R', 41 },
    { "hat-closed", "Closed hat", DrumFamily::cymbal,         'A', 42 },
    { "hat-open",   "Open hat",   DrumFamily::cymbal,         'S', 46 },
    { "hat-pedal",  "Pedal hat",  DrumFamily::cymbal,         'D', 44 },
    { "perc",       "Perc",       DrumFamily::percussion,     'F', 56 },
    { "kick",       "Kick",       DrumFamily::kick,           'Z', 36 },
    { "snare",      "Snare",      DrumFamily::snare,          'X', 38 },
    { "rim",        "Rim",        DrumFamily::snare,          'C', 37 },
    { "clap",       "Clap",       DrumFamily::snare,          'V', 39 },
} };

} // namespace chanticleer
