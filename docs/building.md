# Building Chanticleer on Windows

You need Visual Studio 2026 Community with the **Desktop development with C++**
workload (it includes CMake). About 3 GB of free disk space is enough.

The first build downloads JUCE 8 once (about 5 minutes). After that, building needs
no internet. The finished app never goes online.

## In Visual Studio

1. Open Visual Studio 2026 and choose **Open a local folder**. Pick the `repo` folder
   (the one with `CMakeLists.txt` in it).
2. Wait until the Output window says the CMake generation finished.
3. In the toolbar, pick the **Visual Studio 2026, 64-bit** configuration and the
   **Release** build.
4. Choose **Build > Build All**.

## From a terminal

    cmake --preset vs2026
    cmake --build --preset release
    ctest --preset release

## Where the results are

| What | Where |
| --- | --- |
| Standalone app | `build/app/Chanticleer_artefacts/Release/Standalone/Chanticleer.exe` |
| VST3 plugin | `build/app/Chanticleer_artefacts/Release/VST3/Chanticleer.vst3` |

The app keeps its settings in a `Chanticleer data` folder next to `Chanticleer.exe`.
If it can't write there (for example a read-only USB stick, or `C:\Program Files`), it
uses `Documents\Chanticleer data` instead.

## Rendering the factory kits

The Kit Factory turns the recipes in `recipes/` into WAV files. After a build:

    build\kit-factory\ChanticleerKitFactory_artefacts\Release\ChanticleerKitFactory.exe recipes out --round-robins

The WAVs land in `out/<kit id>/` (Git ignores them). The new A3 (`a3-grey-cathedral`,
the kit in the app) and the retired A3 (`a3-analog-box`) are ported to C++ so far; B1
and Bank C still render only with the Python reference. Every GitHub build also renders
both A3 kits, checks them against the Python reference (test T3), and offers the WAVs as the
`Kit-A3-renders` download.

## A note on the offline rule

JUCE's core library brings Windows' network libraries (`WININET.dll`, `WS2_32.dll`)
into the .exe and the .vst3, because it contains classes for web addresses and sockets.
Chanticleer's own code never uses them, and the GitHub build fails if anyone adds such
code to `core/`, `app/` or `tests/`. This was reviewed and accepted at the Phase 0 gate.

To try the plugin in a DAW, copy `Chanticleer.vst3` into the DAW's plugin folder,
or add the `VST3` folder above to the DAW's plugin search paths.
