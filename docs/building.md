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

To try the plugin in a DAW, copy `Chanticleer.vst3` into the DAW's plugin folder,
or add the `VST3` folder above to the DAW's plugin search paths.
