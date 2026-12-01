cmake_minimum_required(VERSION 3.22)
project(RiddimWub VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release)
endif()
# macOS: binario universal (Apple Silicon + Intel)
if(APPLE AND NOT CMAKE_OSX_ARCHITECTURES)
    set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "" FORCE)
endif()

option(RDW_BUILD_TESTS "Compilar las pruebas del núcleo DSP (sin JUCE)" ON)
option(RDW_BUILD_PLUGIN "Compilar el plugin JUCE (VST3 y Standalone)" ON)

# Núcleo DSP: solo cabeceras, sin dependencias
add_library(rdw_dsp INTERFACE)
target_include_directories(rdw_dsp INTERFACE ${CMAKE_CURRENT_SOURCE_DIR}/src)

if(RDW_BUILD_TESTS)
    enable_testing()
    add_executable(rdw_tests tests/dsp_tests.cpp)
    target_link_libraries(rdw_tests PRIVATE rdw_dsp)
    if(NOT MSVC)
        target_compile_options(rdw_tests PRIVATE -Wall -Wextra)
    endif()
    add_test(NAME dsp COMMAND rdw_tests)
endif()

if(RDW_BUILD_PLUGIN)
    add_subdirectory(external/JUCE)

    juce_add_plugin(RiddimWub
        IS_SYNTH TRUE
        NEEDS_MIDI_INPUT TRUE
        NEEDS_MIDI_OUTPUT FALSE
        COPY_PLUGIN_AFTER_BUILD FALSE
        PLUGIN_MANUFACTURER_CODE Rdwb
        PLUGIN_CODE Rwub
        FORMATS VST3 Standalone
        VST3_CATEGORIES Instrument Synth
        PRODUCT_NAME "Riddim Wub"
        COMPANY_NAME "RiddimWub")

    target_sources(RiddimWub PRIVATE
        src/plugin/PluginProcessor.cpp src/plugin/PluginProcessor.h
        src/plugin/PluginEditor.cpp src/plugin/PluginEditor.h
        src/plugin/ui/Look.h src/plugin/ui/Pages.h)

    # Windows: leer el código fuente como UTF-8 (nombres con tildes)
    target_compile_options(RiddimWub PRIVATE $<$<CXX_COMPILER_ID:MSVC>:/utf-8>)

    target_compile_definitions(RiddimWub PUBLIC
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_VST3_CAN_REPLACE_VST2=0)

    target_link_libraries(RiddimWub
        PRIVATE
            rdw_dsp
            juce::juce_audio_utils
        PUBLIC
            juce::juce_recommended_config_flags
            juce::juce_recommended_warning_flags)
endif()
