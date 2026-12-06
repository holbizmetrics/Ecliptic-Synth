cmake_minimum_required(VERSION 3.22)

# The release pipeline passes the version from the git tag (v1.2.3 -> 1.2.3).
set(ECLIPTIC_VERSION "0.1.0" CACHE STRING "Plugin version, major.minor.patch")

project(Ecliptic VERSION ${ECLIPTIC_VERSION} LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

option(ECLIPTIC_BUILD_PLUGIN "Build the Ecliptic plugin (fetches JUCE)" ON)
option(ECLIPTIC_BUILD_TESTS  "Build the unit tests (fetches Catch2)" ON)

include(FetchContent)

# ---------------------------------------------------------------------------
# Plugin
# ---------------------------------------------------------------------------
if(ECLIPTIC_BUILD_PLUGIN)
    FetchContent_Declare(
        JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG        9.0.6
        GIT_SHALLOW    TRUE)
    FetchContent_MakeAvailable(JUCE)

    juce_add_plugin(Ecliptic
        COMPANY_NAME                "Holger Morlok"
        PLUGIN_MANUFACTURER_CODE    Hmrk
        PLUGIN_CODE                 Eclp
        FORMATS                     VST3 Standalone
        PRODUCT_NAME                "Ecliptic"
        IS_SYNTH                    TRUE
        NEEDS_MIDI_INPUT            TRUE
        NEEDS_MIDI_OUTPUT           FALSE
        IS_MIDI_EFFECT              FALSE
        COPY_PLUGIN_AFTER_BUILD     FALSE)

    juce_add_binary_data(EclipticData SOURCES data/bodies.json)

    target_sources(Ecliptic PRIVATE
        Source/BodyDatabase.cpp
        Source/PluginEditor.cpp
        Source/PluginProcessor.cpp)

    target_include_directories(Ecliptic PRIVATE Source)

    target_compile_definitions(Ecliptic PUBLIC
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_VST3_CAN_REPLACE_VST2=0
        JUCE_DISPLAY_SPLASH_SCREEN=0)

    target_link_libraries(Ecliptic
        PRIVATE
            EclipticData
            juce::juce_audio_utils
            juce::juce_dsp
        PUBLIC
            juce::juce_recommended_config_flags
            juce::juce_recommended_lto_flags
            juce::juce_recommended_warning_flags)

    # Host-behaviour stress test (threads, rate/block changes, unprepared calls).
    juce_add_console_app(EclipticStressTest PRODUCT_NAME "EclipticStressTest")
    target_sources(EclipticStressTest PRIVATE
        tests/StressTest.cpp
        Source/BodyDatabase.cpp
        Source/PluginEditor.cpp
        Source/PluginProcessor.cpp)
    target_include_directories(EclipticStressTest PRIVATE Source)
    target_compile_definitions(EclipticStressTest PRIVATE
        JucePlugin_Name="Ecliptic"
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0)
    target_link_libraries(EclipticStressTest
        PRIVATE
            EclipticData
            juce::juce_audio_utils
            juce::juce_dsp
        PUBLIC
            juce::juce_recommended_config_flags
            juce::juce_recommended_warning_flags)

    # Headless smoke test against the real processor (renders audio, optional demo WAV).
    # Built as its own console app that compiles the processor sources again.
    juce_add_console_app(EclipticSmokeTest PRODUCT_NAME "EclipticSmokeTest")
    target_sources(EclipticSmokeTest PRIVATE
        tests/SmokeTest.cpp
        Source/BodyDatabase.cpp
        Source/PluginEditor.cpp
        Source/PluginProcessor.cpp)
    target_include_directories(EclipticSmokeTest PRIVATE Source)
    target_compile_definitions(EclipticSmokeTest PRIVATE
        JucePlugin_Name="Ecliptic"
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0)
    target_link_libraries(EclipticSmokeTest
        PRIVATE
            EclipticData
            juce::juce_audio_utils
            juce::juce_dsp
        PUBLIC
            juce::juce_recommended_config_flags
            juce::juce_recommended_warning_flags)
endif()

# ---------------------------------------------------------------------------
# Tests (pure C++, no JUCE needed)
# ---------------------------------------------------------------------------
if(ECLIPTIC_BUILD_TESTS)
    FetchContent_Declare(
        Catch2
        GIT_REPOSITORY https://github.com/catchorg/Catch2.git
        GIT_TAG        v3.9.1
        GIT_SHALLOW    TRUE)
    FetchContent_MakeAvailable(Catch2)

    add_executable(EclipticTests tests/PitchMathTests.cpp tests/AtmosphereTests.cpp tests/OscillatorTests.cpp tests/FirFilterTests.cpp tests/SystemSpectrumTests.cpp tests/KeplerTests.cpp)
    target_include_directories(EclipticTests PRIVATE Source)
    target_link_libraries(EclipticTests PRIVATE Catch2::Catch2WithMain)

    enable_testing()
    list(APPEND CMAKE_MODULE_PATH ${catch2_SOURCE_DIR}/extras)
    include(Catch)
    catch_discover_tests(EclipticTests)
endif()
