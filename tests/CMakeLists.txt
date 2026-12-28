# Automated tests. Plain C++ with no test framework, so no extra dependency is needed.
# Run them with: ctest --preset release

add_executable(chanticleer_core_tests click_generator_test.cpp)
target_link_libraries(chanticleer_core_tests PRIVATE chanticleer_core)

# The audio side of the app and plugin, linked against the plugin's shared code.
add_executable(chanticleer_processor_tests processor_test.cpp)
target_include_directories(chanticleer_processor_tests PRIVATE
    ${PROJECT_SOURCE_DIR}/app/Source
    $<TARGET_PROPERTY:Chanticleer,INCLUDE_DIRECTORIES>)
target_compile_definitions(chanticleer_processor_tests PRIVATE
    $<TARGET_PROPERTY:Chanticleer,COMPILE_DEFINITIONS>)
target_compile_features(chanticleer_processor_tests PRIVATE cxx_std_20)
target_link_libraries(chanticleer_processor_tests PRIVATE Chanticleer)

# The v0.1 gate's timing and speed test, on the whole app's audio.
add_executable(chanticleer_timing_gate_tests timing_gate_test.cpp)
target_include_directories(chanticleer_timing_gate_tests PRIVATE
    ${PROJECT_SOURCE_DIR}/app/Source
    $<TARGET_PROPERTY:Chanticleer,INCLUDE_DIRECTORIES>)
target_compile_definitions(chanticleer_timing_gate_tests PRIVATE
    $<TARGET_PROPERTY:Chanticleer,COMPILE_DEFINITIONS>)
target_compile_features(chanticleer_timing_gate_tests PRIVATE cxx_std_20)
target_link_libraries(chanticleer_timing_gate_tests PRIVATE Chanticleer)
add_test(NAME timing_gate COMMAND chanticleer_timing_gate_tests)

add_executable(chanticleer_kitfactory_tests kitfactory_test.cpp)
target_link_libraries(chanticleer_kitfactory_tests PRIVATE chanticleer_kitfactory)

if(MSVC)
    target_compile_options(chanticleer_core_tests PRIVATE /W4 /permissive-)
    target_compile_options(chanticleer_kitfactory_tests PRIVATE /W4 /permissive-)
endif()

add_test(NAME kit_factory COMMAND chanticleer_kitfactory_tests)

add_executable(chanticleer_step_tests step_sequencer_test.cpp)
target_link_libraries(chanticleer_step_tests PRIVATE chanticleer_core)
if(MSVC)
    target_compile_options(chanticleer_step_tests PRIVATE /W4 /permissive-)
endif()
add_test(NAME step_timing COMMAND chanticleer_step_tests)

add_executable(chanticleer_effects_tests effects_test.cpp)
target_link_libraries(chanticleer_effects_tests PRIVATE chanticleer_core)
if(MSVC)
    target_compile_options(chanticleer_effects_tests PRIVATE /W4 /permissive-)
endif()
add_test(NAME effects COMMAND chanticleer_effects_tests)

add_test(NAME click_timing COMMAND chanticleer_core_tests)
add_test(NAME processor COMMAND chanticleer_processor_tests)

add_executable(chanticleer_history_tests edit_history_test.cpp)
target_link_libraries(chanticleer_history_tests PRIVATE chanticleer_core)
if(MSVC)
    target_compile_options(chanticleer_history_tests PRIVATE /W4 /permissive-)
endif()
add_test(NAME undo_redo COMMAND chanticleer_history_tests)

add_executable(chanticleer_song_tests song_test.cpp)
target_link_libraries(chanticleer_song_tests PRIVATE chanticleer_core)
if(MSVC)
    target_compile_options(chanticleer_song_tests PRIVATE /W4 /permissive-)
endif()
add_test(NAME song_mode COMMAND chanticleer_song_tests)
