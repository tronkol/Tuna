cmake_minimum_required(VERSION 3.22)
project(TUNA VERSION 1.0.0)
set(CMAKE_CXX_STANDARD 17)

option(TUNA_BUILD_PLUGIN "Build the plugin" ON)
option(TUNA_BUILD_RENDER "Build the headless test / screenshot tool" OFF)

if(DEFINED JUCE_DIR)
    add_subdirectory(${JUCE_DIR} JUCE)
else()
    include(FetchContent)
    FetchContent_Declare(JUCE GIT_REPOSITORY https://github.com/juce-framework/JUCE.git GIT_TAG 8.0.4 GIT_SHALLOW ON)
    FetchContent_MakeAvailable(JUCE)
endif()

set(TUNA_SOURCES Source/PluginProcessor.cpp Source/PluginEditor.cpp)

if(TUNA_BUILD_PLUGIN)
    juce_add_plugin(TUNA
        COMPANY_NAME "TUNA"
        BUNDLE_ID "com.tuna.pitchcorrection"
        PLUGIN_MANUFACTURER_CODE Tuna
        PLUGIN_CODE Tnpc
        FORMATS AU VST3 Standalone
        PRODUCT_NAME "TUNA"
        AU_MAIN_TYPE kAudioUnitType_MusicEffect
        VST3_CATEGORIES Fx Pitch Shift
        IS_SYNTH FALSE NEEDS_MIDI_INPUT TRUE NEEDS_MIDI_OUTPUT FALSE
        COPY_PLUGIN_AFTER_BUILD FALSE)
    target_sources(TUNA PRIVATE ${TUNA_SOURCES})
    target_compile_definitions(TUNA PUBLIC JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0 JUCE_DISPLAY_SPLASH_SCREEN=0)
    target_link_libraries(TUNA PRIVATE juce::juce_audio_utils juce::juce_dsp
        PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_lto_flags)
endif()

if(TUNA_BUILD_RENDER)
    juce_add_console_app(TunaRender PRODUCT_NAME "TunaRender")
    target_sources(TunaRender PRIVATE ${TUNA_SOURCES} Source/Render.cpp)
    target_compile_definitions(TunaRender PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0
        JucePlugin_Name="TUNA" JucePlugin_IsSynth=0 JucePlugin_WantsMidiInput=1 JucePlugin_ProducesMidiOutput=0
        JucePlugin_IsMidiEffect=0 JucePlugin_EditorRequiresKeyboardFocus=0)
    target_link_libraries(TunaRender PRIVATE juce::juce_audio_processors juce::juce_audio_formats juce::juce_gui_basics juce::juce_dsp
        PUBLIC juce::juce_recommended_config_flags)
endif()
