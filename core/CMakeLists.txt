# Core library: sequencer, sound engine, effects and project data. No UI, no JUCE GUI code.

add_library(chanticleer_core STATIC
    src/ClickGenerator.cpp
    src/DrumVoices.cpp
    src/PlayEffects.cpp
    src/SongPlan.cpp
    src/StepSequencer.cpp
)

target_include_directories(chanticleer_core PUBLIC include)

if(MSVC)
    target_compile_options(chanticleer_core PRIVATE /W4 /permissive-)
endif()
