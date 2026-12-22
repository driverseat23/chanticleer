#pragma once

// Tap tempo (L3): tap a button in time and the tempo follows. Used on the message
// thread only. The tempo is the average of the last few gaps between taps, so one
// uneven tap does not throw it off; a pause of more than two seconds starts over.

#include <algorithm>
#include <array>

namespace chanticleer
{

class TapTempo
{
public:
    static constexpr double restartAfterSeconds = 2.0;
    static constexpr int maxGaps = 4;

    // Call on every tap with the time in seconds. Returns the tempo in BPM
    // (40 to 240), or 0 while there are not yet two taps.
    double tap (double timeSeconds) noexcept
    {
        if (numTaps > 0)
        {
            const double gap = timeSeconds - lastTap;
            if (gap <= 0.0 || gap > restartAfterSeconds)
            {
                numGaps = 0;
                nextGap = 0;
                numTaps = 0;
            }
            else
            {
                gaps[static_cast<size_t> (nextGap)] = gap;
                nextGap = (nextGap + 1) % maxGaps;
                numGaps = std::min (numGaps + 1, maxGaps);
            }
        }
        lastTap = timeSeconds;
        ++numTaps;

        if (numGaps == 0)
            return 0.0;

        double sum = 0.0;
        for (int i = 0; i < numGaps; ++i)
            sum += gaps[static_cast<size_t> (i)];
        return std::clamp (60.0 * numGaps / sum, 40.0, 240.0);
    }

private:
    std::array<double, maxGaps> gaps {};
    int numGaps = 0, nextGap = 0, numTaps = 0;
    double lastTap = 0.0;
};

} // namespace chanticleer
