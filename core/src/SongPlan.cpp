#include "chanticleer/SongPlan.h"

#include <cmath>

namespace chanticleer
{

std::vector<SongBlock> makeSongBlocks (const PerformanceRecorder& recording, int stepsPerBar)
{
    using Kind = PerformanceRecorder::Kind;

    // To the nearest bar: stopping a little late does not add an empty one.
    const auto end = recording.getEnd();
    const int bars = static_cast<int> ((end + stepsPerBar / 2) / stepsPerBar);
    if (end <= 0)
        return {};
    const int numBars = std::max (1, bars);
    const int numSteps = numBars * stepsPerBar;

    // Sections change on bar lines only, so they give the blocks.
    std::vector<int> parts (static_cast<size_t> (numBars), -1);
    for (int i = 0; i < recording.size(); ++i)
        if (const auto& item = recording[i]; item.kind == Kind::part)
            if (const int bar = static_cast<int> (item.step) / stepsPerBar; bar < numBars)
                parts[static_cast<size_t> (bar)] = item.number;

    std::vector<SongBlock> blocks;
    std::vector<int> starts; // in steps
    for (int bar = 0; bar < numBars; ++bar)
    {
        const int part = parts[static_cast<size_t> (bar)];
        const bool full = ! blocks.empty() && blocks.back().bars >= SongBlock::maxBars;
        if (blocks.empty() || part >= 0 || full)
        {
            SongBlock block;
            block.part = part >= 0 ? part : (blocks.empty() ? 0 : blocks.back().part);
            block.bars = 0;
            blocks.push_back (block);
            starts.push_back (bar * stepsPerBar);
        }
        ++blocks.back().bars;
    }

    // Moves in time order; a hit is written a little after it was played.
    std::vector<PerformanceRecorder::Item> items;
    for (int i = 0; i < recording.size(); ++i)
        items.push_back (recording[i]);
    std::stable_sort (items.begin(), items.end(), [] (const auto& x, const auto& y)
                      { return x.step != y.step ? x.step < y.step : x.fraction < y.fraction; });

    size_t b = 0;
    int mutes = 0, fillFrom = -1;
    float space = 0.0f, grit = 0.0f;

    auto endOf = [&] (size_t block) { return starts[block] + blocks[block].bars * stepsPerBar; };
    auto closeFill = [&] (int to)
    {
        if (fillFrom >= 0 && to > fillFrom)
            blocks[b].fills.push_back ({ fillFrom - starts[b], to - starts[b] });
        fillFrom = -1;
    };
    auto goTo = [&] (int step)
    {
        while (b + 1 < blocks.size() && step >= endOf (b))
        {
            const bool filling = fillFrom >= 0;
            closeFill (endOf (b));
            ++b;
            blocks[b].mutes = mutes;
            blocks[b].space = space;
            blocks[b].grit = grit;
            if (filling)
                fillFrom = starts[b];
        }
    };

    for (const auto& item : items)
    {
        const int step = static_cast<int> (item.step);
        if (step >= numSteps)
            break;
        goTo (step);
        const double at = step - starts[b] + static_cast<double> (item.fraction);
        const bool atStart = at <= 0.0;
        switch (item.kind)
        {
            case Kind::part: break;
            case Kind::fillOn: if (fillFrom < 0) fillFrom = step; break;
            case Kind::fillOff: closeFill (step); break;
            case Kind::mutes:
                mutes = item.number;
                if (atStart) blocks[b].mutes = mutes;
                else         blocks[b].moves.push_back ({ at, SongMove::Kind::mutes, mutes, 0.0f, 0.0f });
                break;
            case Kind::effects:
                space = item.a;
                grit = item.b;
                if (atStart) { blocks[b].space = space; blocks[b].grit = grit; }
                else         blocks[b].moves.push_back ({ at, SongMove::Kind::effects, 0, space, grit });
                break;
            case Kind::hit:
                blocks[b].moves.push_back ({ at, SongMove::Kind::hit, item.number, item.a, 0.0f });
                break;
        }
    }
    goTo (numSteps - 1);
    closeFill (numSteps);
    return blocks;
}

} // namespace chanticleer
