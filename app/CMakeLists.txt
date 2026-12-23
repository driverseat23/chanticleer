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
    Source/KitLoader.cpp
    Source/Theme.cpp
)

# Factory kits are rendered from recipes/ while building (rule 2: no audio in Git)
# and packed into the .exe and .vst3. The list of files comes from kit.json.
set(CHANTICLEER_FACTORY_KITS "bank-a/a3-grey-cathedral")
set(kit_render_dir "${CMAKE_BINARY_DIR}/kits")
set(kit_files "")

foreach(kit_path IN LISTS CHANTICLEER_FACTORY_KITS)
    set(kit_dir "${PROJECT_SOURCE_DIR}/recipes/${kit_path}")
    file(READ "${kit_dir}/kit.json" kit_json)
    string(JSON kit_id GET "${kit_json}" id)
    string(JSON pad_count LENGTH "${kit_json}" pads)
    math(EXPR last_pad "${pad_count} - 1")

    set(kit_outputs "${kit_render_dir}/${kit_id}/kit.json")
    set(kit_inputs "${kit_dir}/kit.json")
    foreach(i RANGE ${last_pad})
        string(JSON pad_name GET "${kit_json}" pads ${i} pad)
        string(JSON recipe_file GET "${kit_json}" pads ${i} recipe)
        list(APPEND kit_inputs "${kit_dir}/${recipe_file}")
        file(READ "${kit_dir}/${recipe_file}" recipe_json)
        string(JSON round_robins ERROR_VARIABLE no_rr GET "${recipe_json}" variations round_robins)
        if(no_rr)
            set(round_robins 1)
        endif()
        foreach(k RANGE 1 ${round_robins})
            list(APPEND kit_outputs "${kit_render_dir}/${kit_id}/${pad_name}-rr${k}.wav")
        endforeach()
    endforeach()

    add_custom_command(
        OUTPUT ${kit_outputs}
        COMMAND $<TARGET_FILE:ChanticleerKitFactory> "${PROJECT_SOURCE_DIR}/recipes" "${kit_render_dir}" --kit ${kit_id} --round-robins
        COMMAND ${CMAKE_COMMAND} -E copy "${kit_dir}/kit.json" "${kit_render_dir}/${kit_id}/kit.json"
        DEPENDS ChanticleerKitFactory ${kit_inputs}
        COMMENT "Rendering factory kit ${kit_id}"
        VERBATIM)
    list(APPEND kit_files ${kit_outputs})
endforeach()

set_source_files_properties(${kit_files} PROPERTIES GENERATED TRUE)
juce_add_binary_data(ChanticleerFactoryKits
    HEADER_NAME FactoryKits.h
    NAMESPACE FactoryKits
    SOURCES ${kit_files})
set_target_properties(ChanticleerFactoryKits PROPERTIES POSITION_INDEPENDENT_CODE TRUE)

# The shared design system (design/, a git submodule): colours and sizes from its
# tokens.json, and its fonts (SIL Open Font License) and marks packed into the
# .exe so it stays portable.
set(design_dir "${PROJECT_SOURCE_DIR}/design")
if(NOT EXISTS "${design_dir}/tokens.json")
    message(FATAL_ERROR "design/ is empty. Run: git submodule update --init")
endif()
include("${CMAKE_CURRENT_SOURCE_DIR}/cmake/DesignTokens.cmake")
generate_design_tokens("${design_dir}/tokens.json" "${CMAKE_CURRENT_BINARY_DIR}/generated/DesignTokens.h")
target_include_directories(Chanticleer PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/generated")

juce_add_binary_data(ChanticleerDesignAssets
    HEADER_NAME DesignAssets.h
    NAMESPACE DesignAssets
    SOURCES
        "${design_dir}/fonts/BarlowCondensed-SemiBold.ttf"
        "${design_dir}/fonts/BarlowCondensed-Bold.ttf"
        "${design_dir}/fonts/Barlow-Regular.ttf"
        "${design_dir}/fonts/ShareTechMono-Regular.ttf"
        "${design_dir}/assets/Logos/chanticleer-mark.svg"
        "${design_dir}/assets/Logos/chanticleer-mark-on-dark.svg")
set_target_properties(ChanticleerDesignAssets PROPERTIES POSITION_INDEPENDENT_CODE TRUE)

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
        ChanticleerFactoryKits
        ChanticleerDesignAssets
        juce::juce_audio_utils
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags
)

# Licence notices travel with every copy (AGPLv3 and the fonts' Open Font License):
# a Licences folder next to the .exe, and inside the .vst3 bundle.
set(CHANTICLEER_NOTICES
    ${PROJECT_SOURCE_DIR}/NOTICES.txt
    ${PROJECT_SOURCE_DIR}/LICENSE
    ${design_dir}/fonts/OFL-Barlow.txt
    ${design_dir}/fonts/OFL-ShareTechMono.txt)
add_custom_command(TARGET Chanticleer_Standalone POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:Chanticleer_Standalone>/Licences"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different ${CHANTICLEER_NOTICES} "$<TARGET_FILE_DIR:Chanticleer_Standalone>/Licences")
add_custom_command(TARGET Chanticleer_VST3 POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:Chanticleer_VST3>/../Resources/Licences"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different ${CHANTICLEER_NOTICES} "$<TARGET_FILE_DIR:Chanticleer_VST3>/../Resources/Licences")