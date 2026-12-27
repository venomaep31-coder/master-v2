cmake_minimum_required(VERSION 3.22)
project(CurveClipEQ VERSION 0.1.0 LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
set(CMAKE_OSX_DEPLOYMENT_TARGET "10.15" CACHE STRING "")

option(CURVECLIP_CLAP "Also build CLAP (fetches clap-juce-extensions)" OFF)
set(JUCE_DIR_PATH "" CACHE PATH "Local JUCE checkout (optional)")

include(FetchContent)
if(JUCE_DIR_PATH)
    add_subdirectory(${JUCE_DIR_PATH} JUCE)
else()
    FetchContent_Declare(JUCE GIT_REPOSITORY https://github.com/juce-framework/JUCE.git GIT_TAG 8.0.4 GIT_SHALLOW ON)
    FetchContent_MakeAvailable(JUCE)
endif()

set(FORMATS VST3 Standalone)
if(APPLE)
    list(APPEND FORMATS AU)
endif()

juce_add_plugin(CurveClipEQ
    PRODUCT_NAME "CurveClip EQ"
    COMPANY_NAME "CurveClip"
    PLUGIN_MANUFACTURER_CODE Cvcl
    PLUGIN_CODE Ccq1
    VST3_CATEGORIES Fx EQ Distortion
    FORMATS ${FORMATS})

set(SOURCES
    Source/PluginProcessor.cpp Source/PluginEditor.cpp
    Source/dsp/CurveShaper.cpp Source/dsp/SoftClipper.cpp Source/dsp/EqEngine.cpp Source/dsp/OversamplerWrapper.cpp
    Source/ui/EqGraph.cpp Source/ui/CurveEditor.cpp)
target_sources(CurveClipEQ PRIVATE ${SOURCES})
target_compile_definitions(CurveClipEQ PUBLIC JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0 JUCE_DISPLAY_SPLASH_SCREEN=0)
target_link_libraries(CurveClipEQ
    PRIVATE juce::juce_audio_utils juce::juce_dsp
    PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_lto_flags juce::juce_recommended_warning_flags)

if(CURVECLIP_CLAP)
    FetchContent_Declare(clapext GIT_REPOSITORY https://github.com/free-audio/clap-juce-extensions.git GIT_TAG main)
    FetchContent_MakeAvailable(clapext)
    clap_juce_extensions_plugin(TARGET CurveClipEQ CLAP_ID "com.curveclip.eq" CLAP_FEATURES audio-effect equalizer distortion)
endif()

option(CURVECLIP_TESTS "Build offline DSP checks" ON)
if(CURVECLIP_TESTS)
    juce_add_console_app(CurveClipTests)
    target_sources(CurveClipTests PRIVATE Tests/dsp_tests.cpp ${SOURCES})
    target_compile_definitions(CurveClipTests PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JucePlugin_Name="CurveClip EQ")
    target_link_libraries(CurveClipTests PRIVATE juce::juce_audio_utils juce::juce_dsp juce::juce_recommended_config_flags)
    enable_testing()
    add_test(NAME dsp COMMAND CurveClipTests)
endif()
