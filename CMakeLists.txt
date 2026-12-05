cmake_minimum_required(VERSION 3.22)
project(TITMB VERSION 0.1.0)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
include(FetchContent)
FetchContent_Declare(JUCE GIT_REPOSITORY https://github.com/juce-framework/JUCE.git GIT_TAG 8.0.6 GIT_SHALLOW ON)
FetchContent_MakeAvailable(JUCE)
juce_add_binary_data(TITMBAssets SOURCES assets/bg_v1.jpg assets/bg_v2.jpg)
set(TITMB_FORMATS VST3)
if(APPLE)
    list(APPEND TITMB_FORMATS AU)
endif()
juce_add_plugin(TITMB
    COMPANY_NAME "TIT Audio" PLUGIN_MANUFACTURER_CODE Titc PLUGIN_CODE Tmbd
    FORMATS ${TITMB_FORMATS} AU_MAIN_TYPE kAudioUnitType_Effect PRODUCT_NAME "TIT MB"
    IS_SYNTH FALSE NEEDS_MIDI_INPUT FALSE NEEDS_MIDI_OUTPUT FALSE COPY_PLUGIN_AFTER_BUILD FALSE
    VST3_CATEGORIES Fx Dynamics)
target_sources(TITMB PRIVATE Source/PluginProcessor.cpp Source/PluginEditor.cpp)
target_compile_definitions(TITMB PUBLIC JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0 JUCE_DISPLAY_SPLASH_SCREEN=0)
target_link_libraries(TITMB PRIVATE TITMBAssets juce::juce_audio_utils juce::juce_dsp
    PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_lto_flags juce::juce_recommended_warning_flags)
