cmake_minimum_required(VERSION 3.22)
project(ZettaSmartEQ VERSION 0.4.0)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

option(ZETTA_BUILD_TESTS "Build the offline analyzer test" OFF)

# JUCE: use a local copy if JUCE_DIR is given, otherwise download it.
if(DEFINED JUCE_DIR)
    add_subdirectory(${JUCE_DIR} JUCE)
else()
    include(FetchContent)
    FetchContent_Declare(JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG 8.0.4
        GIT_SHALLOW TRUE)
    FetchContent_MakeAvailable(JUCE)
endif()

juce_add_plugin(ZettaSmartEQ
    COMPANY_NAME "Mr Zetta"
    PLUGIN_MANUFACTURER_CODE Ztta
    PLUGIN_CODE ZsEq
    FORMATS VST3
    PRODUCT_NAME "Zetta Smart EQ"
    VST3_CATEGORIES Fx EQ
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE)

target_sources(ZettaSmartEQ PRIVATE
    Source/Profiles.cpp
    Source/SmartAnalyzer.cpp
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp)

target_compile_definitions(ZettaSmartEQ PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_USE_MP3AUDIOFORMAT=1)

target_link_libraries(ZettaSmartEQ
    PRIVATE
        juce::juce_audio_utils
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

if(ZETTA_BUILD_TESTS)
    add_executable(analyzer_test tests/analyzer_test.cpp Source/Profiles.cpp Source/SmartAnalyzer.cpp)
    target_include_directories(analyzer_test PRIVATE Source)

    juce_add_console_app(plugin_test PRODUCT_NAME "plugin_test")
    target_sources(plugin_test PRIVATE tests/plugin_test.cpp)
    target_include_directories(plugin_test PRIVATE Source)
    target_link_libraries(plugin_test PRIVATE ZettaSmartEQ juce::juce_audio_utils juce::juce_dsp)
    target_compile_definitions(plugin_test PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
endif()
