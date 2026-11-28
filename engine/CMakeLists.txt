# The HarmoniQhord audio engine. Plain C++17, no JUCE, no plugin code.
# Later plugins can reuse this folder (the chord table, the 13-gate voice, the oversampling decimator).

add_library(harmoniqhord_engine STATIC
    src/Engine.cpp
    src/Rhythm.cpp
    src/BassLine.cpp
)

target_include_directories(harmoniqhord_engine PUBLIC include)
target_compile_features(harmoniqhord_engine PUBLIC cxx_std_17)

if(HARMONIQHORD_BUILD_TESTS)
    add_executable(harmoniqhord_engine_test tests/engine_test.cpp)
    target_link_libraries(harmoniqhord_engine_test PRIVATE harmoniqhord_engine)
    target_compile_definitions(harmoniqhord_engine_test PRIVATE
        HQH_GOLDEN_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../check/golden")
    add_test(NAME engine COMMAND harmoniqhord_engine_test)
endif()
