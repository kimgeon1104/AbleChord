cmake_minimum_required(VERSION 3.22)
project(AbleChord VERSION 2.1.0)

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
juce_add_plugin(AbleChord
    COMPANY_NAME "LocalDev"
    PLUGIN_MANUFACTURER_CODE Lcdv
    PLUGIN_CODE MPls  # kept from MidiPulse: same VST3 class ID, existing Live sets keep working
    FORMATS VST3
    PRODUCT_NAME "AbleChord"
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT TRUE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS TRUE
    VST3_CATEGORIES Instrument Generator
    COPY_PLUGIN_AFTER_BUILD FALSE)

target_sources(AbleChord PRIVATE
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp)

target_compile_definitions(AbleChord PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0)

target_link_libraries(AbleChord
    PRIVATE
        juce::juce_audio_utils
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

# Offline test of the timing engine (no DAW needed).
juce_add_console_app(AbleChordTest PRODUCT_NAME "AbleChordTest")
target_sources(AbleChordTest PRIVATE Tests/TestMain.cpp)
target_include_directories(AbleChordTest PRIVATE Source)
target_compile_definitions(AbleChordTest PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
target_link_libraries(AbleChordTest PRIVATE
    juce::juce_audio_basics
    juce::juce_gui_basics
    juce::juce_recommended_config_flags)

# Renders the editor to a PNG (layout check without a DAW).
juce_add_console_app(AbleChordShot PRODUCT_NAME "AbleChordShot")
target_sources(AbleChordShot PRIVATE Tests/Snapshot.cpp Source/PluginProcessor.cpp Source/PluginEditor.cpp)
target_include_directories(AbleChordShot PRIVATE Source)
target_compile_definitions(AbleChordShot PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_MODAL_LOOPS_PERMITTED=1 JucePlugin_Name="AbleChord")
target_link_libraries(AbleChordShot PRIVATE juce::juce_audio_utils juce::juce_recommended_config_flags)

# Debug info for the check tool so allocation call stacks can be symbolised.
target_compile_options(AbleChordShot PRIVATE /Zi)
target_link_options(AbleChordShot PRIVATE /DEBUG)
target_link_libraries(AbleChordShot PRIVATE dbghelp)
