cmake_minimum_required(VERSION 3.22)
project(RAAcoustics VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "")

option(OBP_BUILD_PLUGIN "Build the correction plugin" ON)
option(OBP_BUILD_APP "Build the measurement app" ON)
option(OBP_BUILD_TESTS "Build core tests" ON)

# ---- Core DSP (header-only, no JUCE)
add_library(rc_core INTERFACE)
target_include_directories(rc_core INTERFACE ${CMAKE_CURRENT_SOURCE_DIR}/core/include)

if(OBP_BUILD_TESTS)
    enable_testing()
    add_executable(rc_tests core/tests/test_core.cpp)
    target_link_libraries(rc_tests PRIVATE rc_core)
    add_test(NAME rc_tests COMMAND rc_tests)
endif()

if(NOT (OBP_BUILD_PLUGIN OR OBP_BUILD_APP))
    return()
endif()

# ---- JUCE: use a local checkout if JUCE_DIR is given, otherwise fetch it.
if(DEFINED JUCE_DIR)
    add_subdirectory(${JUCE_DIR} juce)
else()
    include(FetchContent)
    FetchContent_Declare(JUCE GIT_REPOSITORY https://github.com/juce-framework/JUCE.git GIT_TAG 8.0.10 GIT_SHALLOW ON)
    FetchContent_MakeAvailable(JUCE)
endif()

set(OBP_COMPANY "Reluctant Astronaut")

if(OBP_BUILD_PLUGIN)
    if(APPLE)
        set(OBP_FORMATS VST3 AU)
    else()
        set(OBP_FORMATS VST3)
    endif()
    juce_add_plugin(RAAcoustics
        COMPANY_NAME "${OBP_COMPANY}"
        BUNDLE_ID com.reluctantastronaut.acoustics
        PLUGIN_MANUFACTURER_CODE Rast
        PLUGIN_CODE Raac
        FORMATS ${OBP_FORMATS}
        PRODUCT_NAME "Reluctant Astronaut Acoustics"
        IS_SYNTH FALSE NEEDS_MIDI_INPUT FALSE NEEDS_MIDI_OUTPUT FALSE
        VST3_CATEGORIES Fx Tools
        AU_MAIN_TYPE kAudioUnitType_Effect
        COPY_PLUGIN_AFTER_BUILD FALSE)
    target_sources(RAAcoustics PRIVATE plugin/Source/PluginProcessor.cpp plugin/Source/PluginEditor.cpp)
    target_compile_definitions(RAAcoustics PUBLIC JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0 JUCE_DISPLAY_SPLASH_SCREEN=0)
    target_link_libraries(RAAcoustics PRIVATE rc_core juce::juce_audio_utils juce::juce_dsp
        PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_lto_flags juce::juce_recommended_warning_flags)
endif()

if(OBP_BUILD_APP)
    juce_add_gui_app(RAAcousticsMeasure
        COMPANY_NAME "${OBP_COMPANY}"
        BUNDLE_ID com.reluctantastronaut.acousticsmeasure
        PRODUCT_NAME "Acoustics Measure"
        MICROPHONE_PERMISSION_ENABLED TRUE
        MICROPHONE_PERMISSION_TEXT "Acoustics Measure records the measurement microphone to measure your room.")
    target_sources(RAAcousticsMeasure PRIVATE app/Source/Main.cpp app/Source/MainComponent.cpp)
    target_compile_definitions(RAAcousticsMeasure PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_DISPLAY_SPLASH_SCREEN=0 JUCE_MODAL_LOOPS_PERMITTED=1
        JUCE_APPLICATION_NAME_STRING="$<TARGET_PROPERTY:RAAcousticsMeasure,JUCE_PRODUCT_NAME>"
        JUCE_APPLICATION_VERSION_STRING="$<TARGET_PROPERTY:RAAcousticsMeasure,JUCE_VERSION>")
    target_link_libraries(RAAcousticsMeasure PRIVATE rc_core juce::juce_audio_utils juce::juce_dsp juce::juce_gui_extra
        PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_lto_flags juce::juce_recommended_warning_flags)
endif()

# ---- Optional: renders the plugin UI to a PNG (design review; uses simulated data)
option(OBP_BUILD_SNAPSHOT "Build the UI snapshot tool" OFF)
if(OBP_BUILD_SNAPSHOT AND OBP_BUILD_PLUGIN)
    juce_add_console_app(obp_snapshot PRODUCT_NAME "obp_snapshot")
    target_sources(obp_snapshot PRIVATE tools/snapshot.cpp plugin/Source/PluginProcessor.cpp plugin/Source/PluginEditor.cpp)
    target_compile_definitions(obp_snapshot PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_MODAL_LOOPS_PERMITTED=1
        JucePlugin_Name="Reluctant Astronaut Acoustics" JUCE_STANDALONE_APPLICATION=1)
    target_link_libraries(obp_snapshot PRIVATE rc_core juce::juce_audio_utils juce::juce_dsp juce::juce_gui_extra)
endif()
