// Song mode (S6): the blocks play in order at the right sample, with repeats, loop,
// tempo, fills and moves, and a recorded performance becomes the same song again.

#include "chanticleer/SongPlan.h"
#include "chanticleer/StepSequencer.h"

#include <cmath>
#include <cstdio>
#include <memory>
#include <vector>

using namespace chanticleer;
using Kind = StepSequencer::Event::Kind;

namespace
{
int failures = 0;

void check (bool condition, const char* what)
{
    if (! condition)
    {
        std::printf ("FAIL: %s\n", what);
        ++failures;
    }
}

struct Heard { long long sample; int pad; float velocity; Kind kind; float second; };

std::vector<Heard> run (StepSequencer& seq, const PatternBank& bank, long long total, int blockSize = 480)
{
    std::vector<Heard> heard;
    std::vector<StepSequencer::Event> events (StepSequencer::maxEventsPerBlock);
    StepSequencer::Beat beats[64];
    for (long long done = 0; done < total;)
    {
        const int n = static_cast<int> (std::min<long long> (blockSize, total - done));
        int numBeats = 0;
        const int count = seq.process (bank, n, events.data(), beats, numBeats, 64);
        for (int i = 0; i < count; ++i)
        {
            const auto& e = events[static_cast<size_t> (i)];
            heard.push_back ({ done + e.offset, e.pad, e.velocity, e.kind, e.second });
        }
        done += n;
    }
    return heard;
}

// Every part plays its own number as a pad on its first step; the fill plays pad 15 on every beat.
std::unique_ptr<PatternBank> makeBank()
{
    auto bank = std::make_unique<PatternBank>();
    for (int p = 0; p < 8; ++p)
        bank->patterns[static_cast<size_t> (p)].set (p, 0, { 1.0f, false });
    for (int s = 0; s < 16; s += 4)
        bank->patterns[PatternBank::fill].set (15, s, { 1.0f, false });
    return bank;
}

SongBlock block (int part, int bars)
{
    SongBlock b;
    b.part = part;
    b.bars = bars;
    return b;
}
} // namespace

int main()
{
    const long long bar = 96000; // 16 steps at 120 BPM and 48 kHz
    const auto bank = makeBank();

    auto start = [] (const SongPlan& plan, int from = 0)
    {
        auto seq = std::make_unique<StepSequencer>();
        seq->prepare (48000.0);
        seq->setTempo (120.0);
        seq->setSong (&plan);
        seq->setSongStart (from);
        seq->reset();
        return seq;
    };

    // In order, with repeats, and then it ends by itself.
    {
        const SongPlan plan ({ block (0, 2), block (3, 1), block (0, 1) });
        check (plan.getNumBars() == 4 && plan.getStartBar (2) == 3, "bars add up");
        for (const int size : { 480, 8192 })
        {
            auto seq = start (plan);
            const auto h = run (*seq, *bank, 6 * bar, size);
            check (h.size() == 4 && h[0].pad == 0 && h[1].pad == 0 && h[2].pad == 3 && h[3].pad == 0
                   && h[1].sample == bar && h[2].sample == 2 * bar && h[3].sample == 3 * bar, "blocks play in order, on the bar");
            check (seq->hasSongEnded(), "the song ends after its last bar");
        }
        auto seq = start (plan, 2);
        const auto h = run (*seq, *bank, 4 * bar);
        check (h.size() == 2 && h[0].pad == 3 && h[0].sample == 0, "it can start from any bar");
    }

    // A long pattern goes on through its block, also when starting in the middle.
    {
        bank->patterns[5].setLength (32);
        bank->patterns[5].set (9, 16, { 1.0f, false });
        const SongPlan plan ({ block (5, 4) });
        auto seq = start (plan, 1);
        const auto h = run (*seq, *bank, 3 * bar);
        check (h.size() == 3 && h[0].pad == 9 && h[1].pad == 5 && h[2].pad == 9, "a two-bar pattern keeps its place");
    }

    // Loop over any range of bars, also across blocks.
    {
        const SongPlan plan ({ block (0, 2), block (1, 2), block (2, 1) });
        auto seq = start (plan);
        seq->setSongLoop (1, 3);
        auto h = run (*seq, *bank, 7 * bar);
        const int expected[] = { 0, 0, 1, 0, 1, 0, 1 };
        bool right = h.size() == 7;
        for (size_t i = 0; right && i < 7; ++i)
            right = h[i].pad == expected[i] && h[i].sample == bar * static_cast<long long> (i);
        check (right, "a loop repeats its bars");
        seq->setSongLoop (0, 0);
        h = run (*seq, *bank, 5 * bar);
        check (h.size() == 2 && h.back().pad == 2 && seq->hasSongEnded(), "without the loop it goes on to the end");
    }

    // A block's own tempo starts exactly on its bar line, and ends with it.
    {
        auto fast = block (1, 1);
        fast.tempo = 240.0;
        const SongPlan plan ({ block (0, 1), fast, block (2, 1), block (3, 1) });
        for (const int size : { 480, 1000, 8192 })
        {
            auto seq = start (plan);
            const auto h = run (*seq, *bank, 4 * bar, size);
            check (h.size() == 4 && h[1].sample == bar && h[2].sample == bar + bar / 2 && h[3].sample == 2 * bar + bar / 2, "tempo changes land on the bar line");
        }
    }

    // The fill in the last bar.
    {
        auto b = block (0, 2);
        b.fillAtEnd = true;
        const SongPlan plan ({ b, block (1, 1) });
        auto seq = start (plan);
        const auto h = run (*seq, *bank, 3 * bar);
        check (h.size() == 6 && h[0].pad == 0 && h[1].pad == 15 && h[1].sample == bar && h[4].pad == 15 && h[5].pad == 1, "a fill leads into the next block");
    }

    // Moves: at their time, in order, and the state is right after a jump.
    {
        auto b = block (0, 2);
        b.mutes = 1;
        b.moves = { { 4.0, SongMove::Kind::mutes, 2, 0.0f, 0.0f }, { 4.5, SongMove::Kind::hit, 7, 0.8f, 0.0f },
                    { 6.25, SongMove::Kind::effects, 0, 0.5f, 0.25f } };
        const SongPlan plan ({ b, block (1, 1) });
        auto seq = start (plan);
        auto h = run (*seq, *bank, 3 * bar);
        check (h.size() == 9, "every move is heard");
        if (h.size() == 9)
        {
            check (h[0].kind == Kind::mutes && h[0].pad == 1 && h[0].sample == 0 && h[1].kind == Kind::step, "a block's mutes come before its first step");
            check (h[2].kind == Kind::mutes && h[2].pad == 2 && h[2].sample == 24000, "mutes change on time");
            check (h[3].kind == Kind::played && h[3].pad == 7 && h[3].sample == 27000 && std::abs (h[3].velocity - 0.8f) < 1e-6f, "a played hit is heard between the steps");
            check (h[4].kind == Kind::effects && h[4].sample == 37500 && h[4].velocity == 0.5f && h[4].second == 0.25f, "the effects pad moves on time");
            check (h[6].kind == Kind::mutes && h[6].pad == 0 && h[7].kind == Kind::effects && h[7].velocity == 0.0f && h[8].pad == 1, "the next block starts with its own");
        }
        seq = start (plan, 1);
        h = run (*seq, *bank, bar);
        check (h.size() == 3 && h[0].pad == 2 && h[1].velocity == 0.5f, "starting later, the mutes and effects are as they should be there");
    }

    // An edit while it plays: a new plan takes over on the next bar; a shorter one ends.
    {
        const SongPlan plan ({ block (0, 4) }), edited ({ block (0, 2), block (4, 2) }), shorter ({ block (0, 1) });
        auto seq = start (plan);
        run (*seq, *bank, bar + 4800);
        seq->setSong (&edited);
        auto h = run (*seq, *bank, bar);
        check (h.size() == 1 && h[0].pad == 4, "an edited song goes on from the same bar");
        seq->setSong (&shorter);
        h = run (*seq, *bank, bar);
        check (h.empty() && seq->hasSongEnded(), "a shorter song ends");
    }

    // A live performance, recorded and played back, sounds the same.
    for (const double swing : { 0.5, 0.66 })
    {
        PerformanceRecorder recorder;
        StepSequencer live;
        live.prepare (48000.0);
        live.setTempo (120.0);
        live.setSwing (swing);
        live.setQuantize (0.0);
        live.setPerformance (&recorder);
        bank->queuedPart = 0;
        live.reset (16); // with a count-in
        run (live, *bank, bar);
        std::vector<Heard> played;
        auto also = [&played, bar] (std::vector<Heard> h, long long from)
        {
            for (auto& x : h)
            {
                x.sample += from;
                played.push_back (x);
            }
        };
        also (run (live, *bank, bar), 0);
        bank->queuedPart = 3;
        also (run (live, *bank, 20000), bar);
        live.recordMove (Kind::played, 6, 0.5f, 0.0f, 7000.0);
        live.recordMove (Kind::mutes, 5, 0.0f, 0.0f, 480.0);
        also (run (live, *bank, bar - 20000 + 100), bar + 20000);
        bank->fillHeld = true;
        also (run (live, *bank, 40000), 2 * bar + 100);
        bank->fillHeld = false;
        live.recordMove (Kind::effects, 0, 0.7f, 0.2f, 480.0);
        also (run (live, *bank, 2 * bar - 40000), 2 * bar + 40100);
        live.recordMove (Kind::effects, 0, 0.0f, 0.0f, 480.0);
        recorder.setEnd (live.getNextStep());

        const auto blocks = makeSongBlocks (recorder, 16);
        check (blocks.size() == 2 && blocks[0].part == 0 && blocks[0].bars == 1 && blocks[1].part == 3 && blocks[1].bars == 3, "each section becomes a block");
        check (blocks.size() == 2 && blocks[1].fills.size() == 1 && blocks[1].fills[0].from == 17 && blocks[1].fills[0].to == 32, "a held fill is kept");

        const SongPlan plan (blocks);
        StepSequencer again;
        again.prepare (48000.0);
        again.setTempo (120.0);
        again.setSwing (swing);
        again.setSong (&plan);
        again.reset();
        std::vector<Heard> steps, hits, mutes;
        for (const auto& h : run (again, *bank, 4 * bar))
            (h.kind == Kind::step ? steps : h.kind == Kind::played ? hits : mutes).push_back (h);

        bool same = true;
        size_t i = 0;
        for (const auto& p : played)
        {
            if (p.sample >= 4 * bar)
                continue;
            same = same && i < steps.size() && steps[i].pad == p.pad && steps[i].sample == p.sample;
            ++i;
        }
        check (same && i == steps.size(), "the song plays what was played live, to the sample");
        check (hits.size() == 1 && hits[0].pad == 6 && std::llabs (hits[0].sample - (bar + 13000)) <= 1, "with the pad hit where it was heard");
        check (mutes.size() == 3 && mutes[0].pad == 5 && std::llabs (mutes[0].sample - (bar + 19520)) <= 1, "and the mutes and effects");
    }

    // Quantized hits go to the step; stopping just after a bar line adds no empty bar.
    {
        PerformanceRecorder recorder;
        StepSequencer live;
        live.prepare (48000.0);
        live.setTempo (120.0);
        live.setPerformance (&recorder);
        bank->queuedPart = 0;
        live.reset();
        run (live, *bank, 6000 * 4 + 4000);
        live.recordMove (Kind::played, 2, 1.0f, 0.0f, 0.0); // two thirds of the way to step 5
        run (live, *bank, bar - 28000 + 3 * 6000); // three steps late
        recorder.setEnd (live.getNextStep());
        const auto blocks = makeSongBlocks (recorder, 16);
        check (blocks.size() == 1 && blocks[0].bars == 1 && blocks[0].moves.size() == 1 && blocks[0].moves[0].at == 5.0, "quantize and a late stop");
        PerformanceRecorder nothing;
        check (makeSongBlocks (nothing, 16).empty(), "nothing played, no song");
    }

    // Handing a new plan over never frees the one being played.
    {
        SongPlanSlot slot;
        auto first = std::make_shared<const SongPlan> (std::vector<SongBlock> { block (0, 1) });
        std::weak_ptr<const SongPlan> watch = first;
        slot.set (std::move (first));
        const auto* playing = slot.acquire();
        slot.set (std::make_shared<const SongPlan>());
        check (! watch.expired() && playing->getNumBars() == 1, "a plan in use stays");
        slot.release();
        slot.set (std::make_shared<const SongPlan>());
        check (watch.expired(), "and goes when it is let go");
    }

    if (failures == 0)
        std::printf ("All song tests passed\n");
    return failures == 0 ? 0 : 1;
}
