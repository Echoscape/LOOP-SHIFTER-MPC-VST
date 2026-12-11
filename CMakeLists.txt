cmake_minimum_required(VERSION 3.22)
project(LoopShifter VERSION 2.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# -DLS_TESTS_ONLY=ON builds just the JUCE-free core tests (no JUCE needed).
option(LS_TESTS_ONLY "Build only the core unit tests" OFF)
set(JUCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/JUCE" CACHE PATH "Path to a JUCE 7 or 8 checkout")

add_library(loopshifter_core STATIC
    Source/core/BrowserModel.cpp
    Source/core/SliceEngine.cpp)
target_include_directories(loopshifter_core PUBLIC Source)
set_target_properties(loopshifter_core PROPERTIES POSITION_INDEPENDENT_CODE ON)

enable_testing()
add_executable(core_tests tests/core_tests.cpp)
target_link_libraries(core_tests PRIVATE loopshifter_core)
add_test(NAME core_tests COMMAND core_tests)

if(LS_TESTS_ONLY)
    return()
endif()

add_subdirectory(${JUCE_DIR} JUCE)

# MPC OS standalone loads VST2 plugins (MPC Plugin SDK's VST2 interface), not VST3.
# Point LS_VST2_SDK at a folder containing the VST2 headers to add a VST2 build.
set(LS_VST2_SDK "" CACHE PATH "VST2 SDK headers, to also build the VST2 that MPC OS loads")
set(LS_FORMATS VST3 Standalone)
if(LS_VST2_SDK)
    juce_set_vst2_sdk_path("${LS_VST2_SDK}")
    list(APPEND LS_FORMATS VST)
endif()

juce_add_plugin(LoopShifter
    COMPANY_NAME                "ECHOSCAPE"
    PLUGIN_MANUFACTURER_CODE    Echo
    PLUGIN_CODE                 LpSh
    PRODUCT_NAME                "Loop Shifter"
    FORMATS                     ${LS_FORMATS}
    IS_SYNTH                    TRUE
    NEEDS_MIDI_INPUT            TRUE
    NEEDS_MIDI_OUTPUT           FALSE
    IS_MIDI_EFFECT              FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS TRUE
    VST3_CATEGORIES             Instrument Sampler
    COPY_PLUGIN_AFTER_BUILD     FALSE)

target_sources(LoopShifter PRIVATE
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp
    Source/ui/BrowserPanel.cpp)

target_compile_definitions(LoopShifter PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_USE_MP3AUDIOFORMAT=1)

target_link_libraries(LoopShifter
    PRIVATE
        loopshifter_core
        juce::juce_audio_utils
        juce::juce_audio_formats
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)
