#pragma once

// Hands pad hits from the window (message thread) to the audio thread without
// locks or allocation: a fixed-size single-producer, single-consumer ring.

#include <array>
#include <atomic>
#include <cstddef>

namespace chanticleer
{

struct PadHit
{
    int pad = 0;
    float velocity = 1.0f; // 0 to 1
    double timeMs = 0.0;   // when the finger landed (juce::Time::getMillisecondCounterHiRes), for recording
};

class TriggerQueue
{
public:
    // Message thread. Returns false if the queue is full (the hit is dropped).
    bool push (PadHit hit) noexcept
    {
        const auto w = writeIndex.load (std::memory_order_relaxed);
        const auto next = (w + 1) % capacity;
        if (next == readIndex.load (std::memory_order_acquire))
            return false;
        items[w] = hit;
        writeIndex.store (next, std::memory_order_release);
        return true;
    }

    // Audio thread.
    bool pop (PadHit& hit) noexcept
    {
        const auto r = readIndex.load (std::memory_order_relaxed);
        if (r == writeIndex.load (std::memory_order_acquire))
            return false;
        hit = items[r];
        readIndex.store ((r + 1) % capacity, std::memory_order_release);
        return true;
    }

private:
    static constexpr std::size_t capacity = 256;
    std::array<PadHit, capacity> items {};
    std::atomic<std::size_t> writeIndex { 0 }, readIndex { 0 };
};

} // namespace chanticleer
