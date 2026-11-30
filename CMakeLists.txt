cmake_minimum_required(VERSION 3.22)
project(MidiPulse VERSION 1.0.0)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

if (MSVC)
    add_compile_options(/utf-8)
endif()

# JUCE: use a local checkout if one exists (default: the one next to LoopbackMixer),
# otherwise download JUCE 8.0.4 at configure time.
set(JUCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../LoopbackMixer/JUCE" CACHE PATH "Local JUCE source (optional)")
if (EXISTS "${JUCE_DIR}/CMakeLists.txt")
    add_subdirectory(${JUCE_DIR} ${CMAKE_BINARY_DIR}/JUCE)
else()
    include(FetchContent)
    FetchContent_Declare(JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG 8.0.4
        GIT_SHALLOW TRUE)
    FetchContent_MakeAvailable(JUCE)
endif()

# Ableton Live has no VST MIDI-effect slot, so this loads as an instrument that
# outputs silent audio plus MIDI. Another track picks up the MIDI via "MIDI From".
juce_add_plugin(MidiPulse
    COMPANY_NAME "LocalDev"
    PLUGIN_MANUFACTURER_CODE Lcdv
    PLUGIN_CODE MPls
    FORMATS VST3
    PRODUCT_NAME "MidiPulse"
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT TRUE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    VST3_CATEGORIES Instrument Generator
    COPY_PLUGIN_AFTER_BUILD FALSE)

target_sources(MidiPulse PRIVATE
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp)

target_compile_definitions(MidiPulse PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0)

target_link_libraries(MidiPulse
    PRIVATE
        juce::juce_audio_utils
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

# Offline test of the timing engine (no DAW needed).
juce_add_console_app(MidiPulseTest PRODUCT_NAME "MidiPulseTest")
target_sources(MidiPulseTest PRIVATE Tests/TestMain.cpp)
target_include_directories(MidiPulseTest PRIVATE Source)
target_compile_definitions(MidiPulseTest PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
target_link_libraries(MidiPulseTest PRIVATE
    juce::juce_audio_basics
    juce::juce_recommended_config_flags)

# Renders the editor to a PNG (layout check without a DAW).
juce_add_console_app(MidiPulseShot PRODUCT_NAME "MidiPulseShot")
target_sources(MidiPulseShot PRIVATE Tests/Snapshot.cpp Source/PluginProcessor.cpp Source/PluginEditor.cpp)
target_include_directories(MidiPulseShot PRIVATE Source)
target_compile_definitions(MidiPulseShot PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JucePlugin_Name="MidiPulse")
target_link_libraries(MidiPulseShot PRIVATE juce::juce_audio_utils juce::juce_recommended_config_flags)
