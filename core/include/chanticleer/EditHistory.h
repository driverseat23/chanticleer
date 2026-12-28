#pragma once

// Undo and redo (S8). Each edit keeps a copy of the whole song as it was before
// (about 70 KB), so undo always brings back exactly what was there, whatever kind
// of edit it was. Used off the audio thread only: it allocates memory.

#include "chanticleer/SongPlan.h"
#include "chanticleer/StepSequencer.h"

#include <array>
#include <cstddef>
#include <deque>
#include <string>
#include <vector>

namespace chanticleer
{

// Everything an edit can change. New kinds of song data are added here.
struct SongState
{
    std::vector<PatternData> patterns = std::vector<PatternData> (PatternBank::numPatterns);
    std::array<std::string, PatternBank::numSections> names;
    std::shared_ptr<const SongPlan> song; // every edit of the song makes a new one, so comparing the pointer is enough
    int metre = 0;
    double tempo = 120.0;
    double swing = 0.5;

    bool operator== (const SongState&) const = default;
};

class EditHistory
{
public:
    // Several quick tempo changes in a row (holding +, tapping the tempo) are one
    // edit, and so are several swing changes. Every step edit is its own.
    enum class Kind { steps, tempo, swing };

    static constexpr std::size_t maxEdits = 200;
    static constexpr double joinWithinSeconds = 2.0;

    // Starts over from this song: nothing to undo.
    void reset (const SongState& now)
    {
        undoStack.clear();
        redoStack.clear();
        current = now;
        canJoin = false;
    }

    // Call after an edit, with the song as it is now. Does nothing if nothing changed.
    void commit (const SongState& now, Kind kind, double timeSeconds)
    {
        if (now == current)
            return;

        const bool joins = canJoin && kind != Kind::steps && kind == lastKind
                           && timeSeconds - lastTime <= joinWithinSeconds;
        if (! joins)
        {
            undoStack.push_back (current);
            if (undoStack.size() > maxEdits)
                undoStack.pop_front();
        }
        current = now;
        redoStack.clear();
        lastKind = kind;
        lastTime = timeSeconds;
        canJoin = true;

        // Moved and moved back: there is nothing left to undo.
        if (joins && undoStack.back() == current)
        {
            undoStack.pop_back();
            canJoin = false;
        }
    }

    bool canUndo() const noexcept { return ! undoStack.empty(); }
    bool canRedo() const noexcept { return ! redoStack.empty(); }

    // The song to go back (or forward) to. Only call when canUndo() (or canRedo()).
    const SongState& undo()
    {
        redoStack.push_back (current);
        current = undoStack.back();
        undoStack.pop_back();
        canJoin = false;
        return current;
    }

    const SongState& redo()
    {
        undoStack.push_back (current);
        current = redoStack.back();
        redoStack.pop_back();
        canJoin = false;
        return current;
    }

private:
    std::deque<SongState> undoStack;
    std::vector<SongState> redoStack;
    SongState current;
    Kind lastKind = Kind::steps;
    double lastTime = 0.0;
    bool canJoin = false;
};

} // namespace chanticleer
