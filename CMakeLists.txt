cmake_minimum_required(VERSION 3.22)

project(Keeper VERSION 1.1.0)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# JUCE: lokaler Pfad (-DJUCE_PATH=...) oder automatischer Download
if(DEFINED JUCE_PATH)
    add_subdirectory(${JUCE_PATH} JUCE)
else()
    include(FetchContent)
    FetchContent_Declare(
        JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG 8.0.4
        GIT_SHALLOW ON)
    FetchContent_MakeAvailable(JUCE)
endif()

# CLAP (Bitwig u.a.) ueber clap-juce-extensions
if(NOT KEEPER_NO_CLAP)
    include(FetchContent)
    FetchContent_Declare(
        clap-juce-extensions
        GIT_REPOSITORY https://github.com/free-audio/clap-juce-extensions.git
        GIT_TAG main
        GIT_SUBMODULES_RECURSE TRUE
        EXCLUDE_FROM_ALL)
    FetchContent_MakeAvailable(clap-juce-extensions)
endif()

juce_add_plugin(Keeper
    COMPANY_NAME "Dani Koenig"
    BUNDLE_ID "ch.danikoenig.keeper"
    PLUGIN_MANUFACTURER_CODE Dkng
    PLUGIN_CODE Kepr
    FORMATS VST3 AU
    AU_MAIN_TYPE kAudioUnitType_MusicDevice
    PRODUCT_NAME "KEEPER"
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE
    VST3_CATEGORIES Instrument Sampler)

target_sources(Keeper PRIVATE
    Source/Tape.cpp
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp
    Source/Look.cpp)

target_compile_definitions(Keeper PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
)

target_link_libraries(Keeper
    PRIVATE
        juce::juce_audio_utils
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

if(NOT KEEPER_NO_CLAP)
    target_compile_definitions(Keeper PUBLIC KEEPER_HAS_CLAP=1)
    target_link_libraries(Keeper PRIVATE clap_juce_extensions)
    clap_juce_extensions_plugin(TARGET Keeper
        CLAP_ID "ch.danikoenig.keeper"
        CLAP_FEATURES instrument sampler stereo)
endif()

# Optionaler Test (nur lokal): -DKEEPER_TEST_SRC=tests/Smoke.cpp
if(KEEPER_TEST_SRC)
    target_compile_definitions(Keeper PUBLIC JUCE_MODAL_LOOPS_PERMITTED=1)
    add_executable(KeeperTest ${KEEPER_TEST_SRC})
    target_link_libraries(KeeperTest PRIVATE Keeper)
    target_include_directories(KeeperTest PRIVATE $<TARGET_PROPERTY:Keeper,INCLUDE_DIRECTORIES>)
    target_compile_definitions(KeeperTest PRIVATE $<TARGET_PROPERTY:Keeper,COMPILE_DEFINITIONS>)
endif()
