cmake_minimum_required(VERSION 3.22)
project(PsyCut VERSION 0.2.0)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

include(FetchContent)
FetchContent_Declare(JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG 8.0.6
    GIT_SHALLOW ON)
FetchContent_MakeAvailable(JUCE)

if(APPLE)
    set(PSYCUT_FORMATS VST3 AU)
else()
    set(PSYCUT_FORMATS VST3)
endif()

juce_add_plugin(PsyCut
    COMPANY_NAME "Erreti"
    PLUGIN_MANUFACTURER_CODE Errt
    PLUGIN_CODE Pcut
    FORMATS ${PSYCUT_FORMATS}
    PRODUCT_NAME "PsyCut"
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    VST3_CATEGORIES Fx
    AU_MAIN_TYPE kAudioUnitType_Effect
    COPY_PLUGIN_AFTER_BUILD FALSE)

# sources can sit in ./Source or directly in the repository root
set(PSY_SRC_DIR ${CMAKE_CURRENT_SOURCE_DIR}/Source)
if(NOT EXISTS ${PSY_SRC_DIR}/PluginProcessor.cpp)
    set(PSY_SRC_DIR ${CMAKE_CURRENT_SOURCE_DIR})
endif()

target_sources(PsyCut PRIVATE
    ${PSY_SRC_DIR}/PluginProcessor.cpp
    ${PSY_SRC_DIR}/PluginProcessor.h
    ${PSY_SRC_DIR}/PluginEditor.cpp
    ${PSY_SRC_DIR}/PluginEditor.h
    ${PSY_SRC_DIR}/CutEngine.h)
target_include_directories(PsyCut PRIVATE ${PSY_SRC_DIR})

target_compile_definitions(PsyCut PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0)

target_link_libraries(PsyCut
    PRIVATE juce::juce_audio_utils
    PUBLIC juce::juce_recommended_config_flags
           juce::juce_recommended_warning_flags)
