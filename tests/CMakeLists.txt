# Automated tests. Plain C++ with no test framework, so no extra dependency is needed.
# Run them with: ctest --test-dir build -C Release

add_executable(chanticleer_core_tests click_generator_test.cpp)
target_link_libraries(chanticleer_core_tests PRIVATE chanticleer_core)

add_test(NAME core_click_generator COMMAND chanticleer_core_tests)
