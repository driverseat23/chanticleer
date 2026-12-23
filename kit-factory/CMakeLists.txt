# Kit Factory: renders factory sounds from recipes/ (docs/recipe-format.md).
# The library is plain C++; the command-line tool uses juce_core for JSON and files.

add_library(chanticleer_kitfactory STATIC
    src/Dsp.cpp
    src/Models.cpp
    src/AcousticModels.cpp
    src/NumpyRandom.cpp
)
target_include_directories(chanticleer_kitfactory PUBLIC include)
if(MSVC)
    target_compile_options(chanticleer_kitfactory PRIVATE /W4 /permissive-)
endif()

juce_add_console_app(ChanticleerKitFactory PRODUCT_NAME "ChanticleerKitFactory")
target_sources(ChanticleerKitFactory PRIVATE tool/main.cpp)
target_compile_definitions(ChanticleerKitFactory PRIVATE
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_STANDALONE_APPLICATION=1)
target_link_libraries(ChanticleerKitFactory
    PRIVATE
        chanticleer_kitfactory
        juce::juce_core
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags)
