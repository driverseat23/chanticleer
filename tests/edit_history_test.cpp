// Tests for undo and redo (EditHistory), without the app around it.

#include "chanticleer/EditHistory.h"

#include <cstdio>

using namespace chanticleer;
using Kind = EditHistory::Kind;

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
} // namespace

int main()
{
    // A pattern's copy brings back every step and the length.
    {
        StepPattern pattern;
        pattern.set (3, 7, { 0.5f, true });
        pattern.set (12, 63, { 1.0f, false });
        pattern.setLength (24);
        const auto copy = pattern.getData();
        const auto before = pattern.get (3, 7);
        pattern.clear();
        pattern.setLength (16);
        pattern.setData (copy);
        check (pattern.getData() == copy && pattern.getLength() == 24, "a pattern comes back from its copy");
        check (pattern.get (3, 7).accent && pattern.get (3, 7).velocity == before.velocity, "with loudness and accent");
    }

    // Undo and redo walk back and forth; a new edit drops what could be redone.
    {
        EditHistory history;
        SongState song;
        history.reset (song);
        check (! history.canUndo() && ! history.canRedo(), "a fresh history is empty");
        history.commit (song, Kind::steps, 0.0);
        check (! history.canUndo(), "no change, nothing to undo");

        const auto empty = song;
        song.patterns[0].cells[12][0] = 100;
        history.commit (song, Kind::steps, 0.0);
        const auto one = song;
        song.patterns[0].cells[12][4] = 100;
        history.commit (song, Kind::steps, 0.1);
        const auto two = song;

        check (history.undo() == one && history.undo() == empty && ! history.canUndo(), "undo goes back one edit at a time");
        check (history.redo() == one && history.redo() == two && ! history.canRedo(), "redo goes forward again");
        history.undo();
        song = one;
        song.patterns[5].cells[1][1] = 50;
        history.commit (song, Kind::steps, 1.0);
        check (! history.canRedo() && history.undo() == one, "a new edit after undo replaces the redo");
    }

    // Quick tempo changes are one edit; a pause, or another kind, starts a new one.
    {
        EditHistory history;
        SongState song;
        history.reset (song);
        for (int i = 0; i < 10; ++i)
        {
            song.tempo += 1.0;
            history.commit (song, Kind::tempo, i * 0.1);
        }
        song.swing = 0.6;
        history.commit (song, Kind::swing, 1.0);
        song.tempo = 90.0;
        history.commit (song, Kind::tempo, 10.0);
        check (history.undo().tempo == 130.0, "a later tempo change is its own edit");
        check (history.undo().swing == 0.5, "swing is its own edit");
        check (history.undo().tempo == 120.0 && ! history.canUndo(), "holding + is one edit");

        // After an undo, a tempo change never joins the edit before it.
        song = {};
        song.tempo = 121.0;
        history.commit (song, Kind::tempo, 10.1);
        song.tempo = 120.0;
        history.commit (song, Kind::tempo, 10.2);
        check (! history.canUndo(), "up one and down one leaves nothing to undo");
    }

    // The history has a limit, and keeps the newest edits.
    {
        EditHistory history;
        SongState song;
        history.reset (song);
        for (int i = 1; i <= static_cast<int> (EditHistory::maxEdits) + 50; ++i)
        {
            song.patterns[0].length = 1 + i % 64;
            history.commit (song, Kind::steps, i);
        }
        std::size_t undone = 0;
        while (history.canUndo())
        {
            history.undo();
            ++undone;
        }
        check (undone == EditHistory::maxEdits, "the history stops growing at its limit");
    }

    if (failures == 0)
        std::printf ("All undo and redo tests passed.\n");
    return failures == 0 ? 0 : 1;
}
