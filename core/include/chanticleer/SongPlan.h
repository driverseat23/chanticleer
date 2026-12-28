#pragma once

// Song mode (S6, M2): the song as a row of blocks. Each block plays one part (a
// section's A or B) for a number of bars, with its own mutes, fill and tempo. A block
// from a recorded performance also holds its moves: fills, mutes, effects and pad hits,
// placed inside the block so they stay with it when blocks are reordered.
//
// A SongPlan never changes once it is made: an edit makes a new one. SongPlanSlot hands
// the newest to the audio thread without locks, and frees old ones off the audio thread.

#include "chanticleer/PerformanceRecorder.h"

#include <algorithm>
#include <atomic>
#include <memory>
#include <vector>

namespace chanticleer
{

// Positions are in steps from the start of the block. Between two steps the fraction is
// of the way from one to the next, so moves follow the swing.
struct SongMove
{
    enum class Kind { mutes, effects, hit };

    double at = 0.0;
    Kind kind = Kind::hit;
    int number = 0;                 // mutes: one bit per drum group; hit: the pad slot
    float a = 0.0f, b = 0.0f;       // effects: space and grit; hit: a = velocity

    bool operator== (const SongMove&) const = default;
};

struct SongFill
{
    int from = 0, to = 0; // steps, `to` not included

    bool operator== (const SongFill&) const = default;
};

struct SongBlock
{
    static constexpr int maxBars = 64;

    int part = 0;             // as in PatternBank
    int bars = 4;
    bool fillAtEnd = false;   // its last bar is the fill
    double tempo = 0.0;       // 0: the song's tempo
    int mutes = 0;            // from its start, one bit per drum group
    float space = 0.0f, grit = 0.0f; // the effects pad at its start
    std::vector<SongFill> fills;
    std::vector<SongMove> moves; // in time order

    bool hasMoves() const noexcept { return ! fills.empty() || ! moves.empty() || space > 0.0f || grit > 0.0f; }
    bool operator== (const SongBlock&) const = default;
};

class SongPlan
{
public:
    static constexpr int maxBlocks = 500;

    SongPlan() = default;
    explicit SongPlan (std::vector<SongBlock> b) : blocks (std::move (b))
    {
        if (blocks.size() > static_cast<size_t> (maxBlocks))
            blocks.resize (static_cast<size_t> (maxBlocks));
        for (size_t i = 0; i < blocks.size(); ++i)
        {
            blocks[i].bars = std::clamp (blocks[i].bars, 1, SongBlock::maxBars);
            for (int bar = 0; bar < blocks[i].bars; ++bar)
                places.push_back ({ static_cast<int> (i), bar });
        }
    }

    struct Place { int block, barInBlock; };

    int getNumBars() const noexcept { return static_cast<int> (places.size()); }
    Place locate (int bar) const noexcept { return places[static_cast<size_t> (bar)]; }
    const std::vector<SongBlock>& getBlocks() const noexcept { return blocks; }
    int getStartBar (int block) const noexcept
    {
        int bar = 0;
        for (int i = 0; i < block && i < static_cast<int> (blocks.size()); ++i)
            bar += blocks[static_cast<size_t> (i)].bars;
        return bar;
    }

private:
    std::vector<SongBlock> blocks;
    std::vector<Place> places; // one for each bar of the song
};

// Turns a recorded performance into blocks.
std::vector<SongBlock> makeSongBlocks (const PerformanceRecorder& recording, int stepsPerBar);

// One writer (any thread but audio, one at a time) and one reader (the audio thread).
class SongPlanSlot
{
public:
    // Off the audio thread.
    void set (std::shared_ptr<const SongPlan> plan)
    {
        auto old = std::move (current);
        current = std::move (plan);
        live.store (current.get());
        if (old != nullptr)
            retired.push_back (std::move (old));
        // An old plan goes once the audio thread is not reading it.
        const auto* reading = inUse.load();
        std::erase_if (retired, [reading] (const auto& p) { return p.get() != reading; });
    }
    std::shared_ptr<const SongPlan> get() const { return current; }

    // Audio thread: hold it for one block, then let go. Never waits.
    const SongPlan* acquire() noexcept
    {
        const auto* plan = live.load();
        for (;;)
        {
            inUse.store (plan);
            const auto* again = live.load();
            if (again == plan)
                return plan;
            plan = again;
        }
    }
    void release() noexcept { inUse.store (nullptr); }

private:
    std::shared_ptr<const SongPlan> current;
    std::vector<std::shared_ptr<const SongPlan>> retired;
    std::atomic<const SongPlan*> live { nullptr }, inUse { nullptr };
};

} // namespace chanticleer
