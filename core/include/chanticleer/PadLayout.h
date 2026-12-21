#pragma once

// The 16 pad slots of every kit (E1), in the Play mode 4x4 order from the
// screen sketch: top row first. A kit fills the slots it has sounds for.

#include <array>
#include <string_view>

namespace chanticleer
{

enum class DrumFamily { kicksAndToms, snaresAndClaps, hatsAndCymbals, percussion };

struct PadSlot
{
    std::string_view id;          // pad name used in kit.json
    std::string_view displayName;
    DrumFamily family;
    char key;                     // computer-keyboard key (U5)
    int midiNote;                 // General MIDI drum note (X3)
};

inline constexpr std::array<PadSlot, 16> padSlots { {
    { "crash",      "Crash",      DrumFamily::hatsAndCymbals, '1', 49 },
    { "ride",       "Ride",       DrumFamily::hatsAndCymbals, '2', 51 },
    { "tambourine", "Tambourine", DrumFamily::percussion,     '3', 54 },
    { "shaker",     "Shaker",     DrumFamily::percussion,     '4', 70 },
    { "tom-1",      "Tom 1",      DrumFamily::kicksAndToms,   'Q', 48 },
    { "tom-2",      "Tom 2",      DrumFamily::kicksAndToms,   'W', 47 },
    { "tom-3",      "Tom 3",      DrumFamily::kicksAndToms,   'E', 45 },
    { "tom-floor",  "Floor tom",  DrumFamily::kicksAndToms,   'R', 41 },
    { "hat-closed", "Closed hat", DrumFamily::hatsAndCymbals, 'A', 42 },
    { "hat-open",   "Open hat",   DrumFamily::hatsAndCymbals, 'S', 46 },
    { "hat-pedal",  "Pedal hat",  DrumFamily::hatsAndCymbals, 'D', 44 },
    { "perc",       "Perc",       DrumFamily::percussion,     'F', 56 },
    { "kick",       "Kick",       DrumFamily::kicksAndToms,   'Z', 36 },
    { "snare",      "Snare",      DrumFamily::snaresAndClaps, 'X', 38 },
    { "rim",        "Rim",        DrumFamily::snaresAndClaps, 'C', 37 },
    { "clap",       "Clap",       DrumFamily::snaresAndClaps, 'V', 39 },
} };

} // namespace chanticleer
