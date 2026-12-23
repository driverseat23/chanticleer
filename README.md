# Chanticleer

A virtual drum machine for Windows: program, play and record drum parts, arrange them
into songs, and play them live by touch. It runs fully offline as one portable .exe
and loads as a VST3 plugin in any DAW.

Every factory sound is made in code (synthesis and processing); no recordings or
third-party samples are used.

- Bank A: inspired by The Cure and The Smiths
- Bank B: inspired by trip-hop
- Bank C (in progress): cartoon trap, inspired by thasup

Status: v0.1 (kit A3, touch pads, step patterns, Play mode controls, saving songs).
Licensed under AGPLv3; see NOTICES.txt for the fonts and libraries it includes.

## Build the app

See [docs/building.md](docs/building.md). The build makes the portable app
(Chanticleer.exe, with a Licences folder to keep beside it) and the VST3 plugin.

## Listen to the prototype kits

Requires Python 3 with numpy and scipy:

    pip install numpy scipy
    python prototypes/render_recipes.py

The rendered WAV files appear in `out/`.
