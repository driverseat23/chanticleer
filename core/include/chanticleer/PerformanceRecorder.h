#pragma once

// What was played live, as the audio thread heard it: sections, fills, mutes, effects
// and pad hits, with their time in steps from the start. The memory is set aside once,
// so writing never allocates. Read it only after the recording has ended.

#include <atomic>
#include <cstdint>
#include <vector>

namespace chanticleer
{

class PerformanceRecorder
{
public:
    enum class Kind : std::int32_t { part, fillOn, fillOff, mutes, effects, hit };

    struct Item
    {
        float step;      // whole steps up to 16 million are exact
        float fraction;  // of the way to the next step
        Kind kind;
        std::int32_t number;
        float a, b;
    };

    static constexpr int capacity = 40000;
    static constexpr int keptForOthers = 8000; // effects moves stop first

    PerformanceRecorder() : items (static_cast<size_t> (capacity)) {}

    // Audio thread
    void clear() noexcept { count = 0; endStep = 0; }
    void add (std::int64_t step, double fraction, Kind kind, int number = 0, float a = 0.0f, float b = 0.0f) noexcept
    {
        if (count < (kind == Kind::effects ? capacity - keptForOthers : capacity))
            items[static_cast<size_t> (count++)] = { static_cast<float> (step), static_cast<float> (fraction), kind, number, a, b };
    }
    void setEnd (std::int64_t step) noexcept { endStep = step; }

    // Once it has ended
    int size() const noexcept { return count; }
    const Item& operator[] (int i) const noexcept { return items[static_cast<size_t> (i)]; }
    std::int64_t getEnd() const noexcept { return endStep; }

private:
    std::vector<Item> items;
    int count = 0;
    std::int64_t endStep = 0;
};

} // namespace chanticleer
