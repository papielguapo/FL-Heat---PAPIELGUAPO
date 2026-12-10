cmake_minimum_required(VERSION 3.22)

project(FLHeat VERSION 1.0.0 LANGUAGES C CXX)

option(FLHEAT_ENABLE_LTO "Enable link-time optimisation in Release builds" ON)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Reuse local JUCE installation if available for fast offline builds, otherwise FetchContent
if(DEFINED JUCE_PATH AND EXISTS "${JUCE_PATH}/CMakeLists.txt")
    add_subdirectory("${JUCE_PATH}" "${CMAKE_CURRENT_BINARY_DIR}/JUCE" EXCLUDE_FROM_ALL)
elseif(EXISTS "C:/JUCE/CMakeLists.txt")
    add_subdirectory("C:/JUCE" "${CMAKE_CURRENT_BINARY_DIR}/JUCE" EXCLUDE_FROM_ALL)
elseif(EXISTS "C:/Users/anton/PitchCanvas/build/_deps/juce-src/CMakeLists.txt")
    add_subdirectory("C:/Users/anton/PitchCanvas/build/_deps/juce-src"
                     "${CMAKE_CURRENT_BINARY_DIR}/JUCE"
                     EXCLUDE_FROM_ALL)
else()
    include(FetchContent)
    FetchContent_Declare(
        JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG        8.0.4
        GIT_SHALLOW    TRUE
    )
    FetchContent_MakeAvailable(JUCE)
endif()

juce_add_plugin(FLHeat
    COMPANY_NAME                "papielguapo"
    BUNDLE_ID                   "com.papielguapo.flheat"
    PLUGIN_MANUFACTURER_CODE    Papi
    PLUGIN_CODE                 FlHt
    FORMATS                     VST3 Standalone
    PRODUCT_NAME                "FL HEAT"
    IS_SYNTH                    FALSE
    NEEDS_MIDI_INPUT            FALSE
    NEEDS_MIDI_OUTPUT           FALSE
    IS_MIDI_EFFECT              FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD     FALSE
    VST3_CATEGORIES             "Fx" "Distortion" "Dynamics"
)

juce_add_binary_data(HeatSkinAssets SOURCES Assets/HeatMetal.jpg)

target_sources(FLHeat
    PRIVATE
        Source/PluginProcessor.cpp
        Source/PluginProcessor.h
        Source/PluginEditor.cpp
        Source/PluginEditor.h
        Source/HeatDSP.h
        Source/OcelotLUT.h
        Source/FLStudioLookAndFeel.h
        Source/MetalSkin.h
)

target_include_directories(FLHeat
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/Source
)

target_compile_definitions(FLHeat
    PUBLIC
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_VST3_CAN_REPLACE_VST2=0
        _USE_MATH_DEFINES=1
)

target_link_libraries(FLHeat
    PRIVATE
        HeatSkinAssets
        juce::juce_audio_utils
        juce::juce_audio_processors
        juce::juce_dsp
        juce::juce_gui_basics
        juce::juce_gui_extra
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags
)

option(FLHEAT_BUILD_CHECKS "Build DSP, persistence and UI checks" OFF)
if(FLHEAT_BUILD_CHECKS)
    juce_add_console_app(FLHeatChecks PRODUCT_NAME "FLHeatChecks")
    target_sources(FLHeatChecks PRIVATE Tests/Checks.cpp)
    target_include_directories(FLHeatChecks PRIVATE Source)
    target_link_libraries(FLHeatChecks PRIVATE FLHeat HeatSkinAssets juce::juce_audio_utils juce::juce_dsp)
    target_compile_definitions(FLHeatChecks PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_MODAL_LOOPS_PERMITTED=1)
endif()

if(FLHEAT_ENABLE_LTO)
    target_link_libraries(FLHeat PUBLIC juce::juce_recommended_lto_flags)
endif()

# Inline the DSP hot paths aggressively without changing floating-point semantics.
set_source_files_properties(Source/PluginProcessor.cpp Tests/Checks.cpp PROPERTIES
    COMPILE_OPTIONS "$<$<AND:$<CXX_COMPILER_ID:MSVC>,$<CONFIG:Release>>:/Ob3>")
