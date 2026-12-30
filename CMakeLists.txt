cmake_minimum_required(VERSION 3.22)
project(StereoScope VERSION 0.1.0)

option(SCOPE_TESTS_ONLY "Build only the JUCE-free unit tests" OFF)

if(SCOPE_TESTS_ONLY)
    set(CMAKE_CXX_STANDARD 17)
    enable_testing()
    add_executable(test_meters tests/test_meters.cpp)
    target_include_directories(test_meters PRIVATE Source)
    add_test(NAME meters COMMAND test_meters)
    return()
endif()

include(FetchContent)
FetchContent_Declare(JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG 8.0.4
    GIT_SHALLOW ON)
FetchContent_MakeAvailable(JUCE)

juce_add_plugin(StereoScope
    COMPANY_NAME "Pretzel"
    PLUGIN_MANUFACTURER_CODE Prtz
    PLUGIN_CODE Stsc
    FORMATS VST3 Standalone
    PRODUCT_NAME "Stereo Scope"
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE)

target_sources(StereoScope PRIVATE
    Source/PluginProcessor.cpp
    Source/PluginProcessor.h
    Source/PluginEditor.cpp
    Source/PluginEditor.h
    Source/Meters.h)

target_compile_definitions(StereoScope PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0)

target_link_libraries(StereoScope
    PRIVATE juce::juce_audio_utils juce::juce_dsp
    PUBLIC juce::juce_recommended_config_flags
           juce::juce_recommended_lto_flags)
