cmake_minimum_required(VERSION 3.22)

project(SolarChop VERSION 1.0.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(APPLE)
    set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "Minimum macOS deployment version")
    set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "Build Universal Binary on macOS")
endif()

include(FetchContent)

FetchContent_Declare(
    JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG 8.0.4
    GIT_SHALLOW TRUE
)
FetchContent_MakeAvailable(JUCE)

set(SOLARCHOP_FORMATS VST3 Standalone)
if(APPLE)
    list(APPEND SOLARCHOP_FORMATS AU)
endif()

juce_add_plugin(SolarChop
    COMPANY_NAME "PixyDreams Audio"
    COMPANY_WEBSITE "https://github.com/solarUpdateCode/SolarChop"
    COMPANY_EMAIL "support@pixydreams.audio"
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS TRUE
    COPY_PLUGIN_AFTER_BUILD FALSE
    PLUGIN_MANUFACTURER_CODE PxDr
    PLUGIN_CODE SlCh
    FORMATS ${SOLARCHOP_FORMATS}
    PRODUCT_NAME "SolarChop"
    BUNDLE_ID "com.pixydreams.solarchop"
)

target_sources(SolarChop
    PRIVATE
        Source/PluginProcessor.h
        Source/PluginProcessor.cpp
        Source/PluginEditor.h
        Source/PluginEditor.cpp
        Source/SolarChopDSP.h
        Source/SolarChopUI.h
)

target_compile_definitions(SolarChop
    PUBLIC
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_VST3_CAN_REPLACE_VST2=0
        JUCE_USE_MP3AUDIOFORMAT=1
        JUCE_USE_OGGVORBIS=1
        JUCE_USE_FLAC=1
        JUCE_DISPLAY_SPLASH_SCREEN=0
)

target_link_libraries(SolarChop
    PRIVATE
        juce::juce_audio_utils
        juce::juce_audio_formats
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags
)
