cmake_minimum_required(VERSION 3.22)

# macOS: universal binary (arm64 + x86_64) by default. Must be set before project().
# Override with -DCMAKE_OSX_ARCHITECTURES=arm64 for a single-arch build.
set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "macOS architectures")
set(CMAKE_OSX_DEPLOYMENT_TARGET "10.13" CACHE STRING "Minimum macOS version")

project(DeEsserCIX29 VERSION 1.0.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

if(MSVC)
    # static runtime: the .vst3 does not depend on the VC++ redistributable
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()

option(DEESSER_COPY_AFTER_BUILD "Copy the VST3 into the user/system VST3 folder after building" OFF)
option(DEESSER_BUILD_STANDALONE "Also build a standalone application (handy for testing)" OFF)
option(DEESSER_BUILD_TESTS "Build the headless test host" OFF)

#------------------------------------------------------------------------------
# JUCE: use a local checkout if JUCE_SOURCE_DIR is given, otherwise fetch it.
#------------------------------------------------------------------------------
set(JUCE_SOURCE_DIR "" CACHE PATH "Path to an existing JUCE checkout (optional)")
set(DEESSER_JUCE_TAG "8.0.9" CACHE STRING "JUCE git tag to fetch when JUCE_SOURCE_DIR is empty")

if(JUCE_SOURCE_DIR)
    add_subdirectory(${JUCE_SOURCE_DIR} ${CMAKE_BINARY_DIR}/JUCE EXCLUDE_FROM_ALL)
else()
    include(FetchContent)
    FetchContent_Declare(JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG        ${DEESSER_JUCE_TAG}
        GIT_SHALLOW    TRUE)
    FetchContent_MakeAvailable(JUCE)
endif()

#------------------------------------------------------------------------------
# Plugin
#------------------------------------------------------------------------------
set(DEESSER_FORMATS VST3)
if(DEESSER_BUILD_STANDALONE)
    list(APPEND DEESSER_FORMATS Standalone)
endif()

juce_add_plugin(DeEsserCIX29
    PRODUCT_NAME              "De-EsserCIX29"
    COMPANY_NAME              "CIX29"
    BUNDLE_ID                 "com.cix29.deessercix29"
    PLUGIN_MANUFACTURER_CODE  Cx29
    PLUGIN_CODE               Ds29
    FORMATS                   ${DEESSER_FORMATS}
    IS_SYNTH                  FALSE
    NEEDS_MIDI_INPUT          TRUE      # used for MIDI Learn
    NEEDS_MIDI_OUTPUT         FALSE
    IS_MIDI_EFFECT            FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    VST3_CATEGORIES           "Fx" "Dynamics" "EQ"
    COPY_PLUGIN_AFTER_BUILD   ${DEESSER_COPY_AFTER_BUILD})

target_sources(DeEsserCIX29 PRIVATE
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp
    Source/Parameters.cpp
    Source/DSP/DeEsserEngine.cpp
    Source/DSP/SplitBandProcessor.cpp
    Source/DSP/LookaheadBuffer.cpp
    Source/UI/LookAndFeelDeEsser.cpp
    Source/UI/WaveformDisplay.cpp
    Source/UI/KnobComponent.cpp
    Source/UI/ToggleButton.cpp
    Source/UI/LevelMeter.cpp)

target_include_directories(DeEsserCIX29 PRIVATE Source)

target_compile_definitions(DeEsserCIX29 PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0)

target_link_libraries(DeEsserCIX29
    PRIVATE
        juce::juce_audio_utils
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

#------------------------------------------------------------------------------
# Optional headless test host (loads the built VST3 and exercises it)
#------------------------------------------------------------------------------
if(DEESSER_BUILD_TESTS)
    juce_add_console_app(DeEsserTestHost PRODUCT_NAME "DeEsserTestHost")
    target_sources(DeEsserTestHost PRIVATE Tests/TestHost.cpp)
    target_compile_definitions(DeEsserTestHost PRIVATE
        JUCE_PLUGINHOST_VST3=1
        JUCE_MODAL_LOOPS_PERMITTED=1
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0)
    target_link_libraries(DeEsserTestHost PRIVATE
        juce::juce_audio_processors
        juce::juce_audio_utils
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags)
    add_dependencies(DeEsserTestHost DeEsserCIX29_VST3)

    # Compiles the plugin sources directly (no plugin wrapper) to test internals
    # and to render the editor to an image.
    juce_add_console_app(DeEsserInProcessTest PRODUCT_NAME "DeEsserInProcessTest")
    get_target_property(DEESSER_SOURCES DeEsserCIX29 SOURCES)
    list(FILTER DEESSER_SOURCES INCLUDE REGEX "^Source/")
    target_sources(DeEsserInProcessTest PRIVATE Tests/InProcessTest.cpp ${DEESSER_SOURCES})
    target_include_directories(DeEsserInProcessTest PRIVATE Source)
    target_compile_definitions(DeEsserInProcessTest PRIVATE
        JucePlugin_Name="De-EsserCIX29"
        JUCE_MODAL_LOOPS_PERMITTED=1
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0)
    target_link_libraries(DeEsserInProcessTest PRIVATE
        juce::juce_audio_utils
        juce::juce_dsp
        juce::juce_recommended_config_flags)
endif()
