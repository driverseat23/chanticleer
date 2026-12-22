# Chanticleer: rules for Claude Code

Chanticleer is a virtual drum machine for Windows: a step and song sequencer with
two factory sound banks (A: Cure and Smiths inspired; B: trip-hop), shipped as one
portable .exe and as a VST3 plugin. The full requirements spec lives in the owner's
"Music Creation" Project on claude.ai; requirement IDs (P1, S5, E2, U1, T3 and so on)
refer to it.

## Hard rules (never break these)

1. **Offline only.** No network code of any kind: no update checks, telemetry,
   licence checks, web fonts or downloads at runtime.
2. **No audio files in Git.** WAV, FLAC, AIFF, MP3 and OGG are git-ignored. Factory
   sounds are rendered from `recipes/` at build time.
3. **Factory sounds are 100% virtual.** Only synthesis and processing in code. Never
   add recordings or third-party samples to the factory banks.
4. **Real-time safe audio thread.** No memory allocation, locks, file access or
   logging on the audio thread.
5. **Portable build.** Windows 10 and 11, 64-bit; static MSVC runtime; no installer,
   registry entries or admin rights. User data goes in a folder next to the .exe.
6. **License.** AGPLv3. Ask before adding any dependency, and check its license fits.

## Stack

C++20, JUCE 8, CMake, Visual Studio 2026 Community. One core library (no UI) wrapped
as a standalone app and a VST3 plugin. Python is used only for sound prototypes and
the reference renderer in `prototypes/`.

## Repo layout

| Folder | Holds |
| --- | --- |
| `core/` | Sequencer, sound engine, effects, project data (no UI) |
| `app/` | UI, standalone and VST3 wrappers |
| `kit-factory/` | Command-line tool that renders recipes into kits |
| `recipes/` | One JSON recipe per sound (format: `docs/recipe-format.md`) |
| `prototypes/` | Python sound prototypes and `render_recipes.py`, the reference renderer |
| `tests/` | Automated tests |
| `docs/` | Formats and how-tos |

## Interface rules

Touch-first (U1 to U6): everything works by finger on a touch-screen laptop, with
long-press instead of right-click and nothing that depends on hovering. Three modes
share one project: Junior (for a 7-year-old: no reading needed, nothing can be
deleted, volume cap), Play (live) and Studio (full control). English only.

Visual design rules: @design/DESIGN.md
Component guidelines are in design/components/ and HTML mockups in design/mockups/. Read the relevant ones before building UI.

## How to work with the owner

- The owner is a musician with close to zero coding experience. Explain what you did
  and why in plain language, without jargon, in a few sentences.
- One issue per change, on its own branch. Keep commits small with clear messages.
- Run the tests before every commit. Never commit with failing tests.
- Sounds are judged by ear: when a change affects sound, render a before/after and
  ask the owner to listen. Never change an approved recipe without asking.
- When unsure, ask instead of guessing.
