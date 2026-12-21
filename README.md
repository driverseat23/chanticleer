# Chanticleer

A virtual drum machine for Windows: program, play and record drum parts, arrange them
into songs, and play them live by touch. It runs fully offline as one portable .exe
and loads as a VST3 plugin in any DAW.

Every factory sound is made in code (synthesis and processing); no recordings or
third-party samples are used.

- Bank A: inspired by The Cure and The Smiths
- Bank B: inspired by trip-hop

Status: Phase 0 (foundations). Licensed under AGPLv3.

## Build the app

See [docs/building.md](docs/building.md). Phase 0 builds an empty app and VST3 plugin
that play a click on every beat.

## Listen to the prototype kits

Requires Python 3 with numpy and scipy:

    pip install numpy scipy
    python prototypes/render_recipes.py

The rendered WAV files appear in `out/`.
