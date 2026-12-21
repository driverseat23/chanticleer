# The app: one JUCE plugin target that builds both the standalone .exe and the VST3.

juce_add_plugin(Chanticleer
    PRODUCT_NAME "Chanticleer"
    COMPANY_NAME "Chanticleer"
    BUNDLE_ID "org.chanticleer.drummachine"
    PLUGIN_MANUFACTURER_CODE Chnt
    PLUGIN_CODE Chdm
    FORMATS Standalone VST3
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    # Never copy the plugin into system folders: that needs admin rights (rule 5).
    COPY_PLUGIN_AFTER_BUILD FALSE
    VST3_CATEGORIES Instrument Drum
)

target_sources(Chanticleer PRIVATE
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp
    Source/StandaloneApp.cpp
)

target_compile_definitions(Chanticleer PUBLIC
    # Offline only (rule 1): leave out JUCE's web browser and its curl network code.
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    # Our own standalone app start-up, so settings live next to the .exe (rule 5).
    JUCE_USE_CUSTOM_PLUGIN_STANDALONE_APP=1
    JUCE_DISPLAY_SPLASH_SCREEN=0
)

target_link_libraries(Chanticleer
    PRIVATE
        chanticleer_core
        juce::juce_audio_utils
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags
)
