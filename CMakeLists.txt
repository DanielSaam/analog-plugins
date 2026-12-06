cmake_minimum_required(VERSION 3.22)

project(AnalogPlugins VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Static MSVC runtime: the plugins then run on machines without the VC++ redistributable.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

# Universal binaries if anyone builds on a Mac later.
if(APPLE AND NOT CMAKE_OSX_ARCHITECTURES)
    set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "" FORCE)
endif()

option(ANALOG_BUILD_PLUGINS "Build the plugins (needs JUCE)" ON)
option(ANALOG_BUILD_TESTS "Build the DSP unit tests" ON)

# Shared code ---------------------------------------------------------------

# DSP building blocks: header-only, plain C++, no JUCE (testable on its own).
add_library(analog_dsp INTERFACE)
add_library(analog::dsp ALIAS analog_dsp)
target_include_directories(analog_dsp INTERFACE shared/dsp/include)

if(ANALOG_BUILD_PLUGINS)
    add_subdirectory(libs/JUCE EXCLUDE_FROM_ALL)

    # GUI building blocks (look and feel, meters): header-only, uses JUCE.
    add_library(analog_gui INTERFACE)
    add_library(analog::gui ALIAS analog_gui)
    target_include_directories(analog_gui INTERFACE shared/gui/include)

    # Plugin helpers (state handling): header-only, uses JUCE.
    add_library(analog_plugin INTERFACE)
    add_library(analog::plugin ALIAS analog_plugin)
    target_include_directories(analog_plugin INTERFACE shared/plugin/include)

    add_subdirectory(plugins/BusComp)
    add_subdirectory(plugins/FlowVocalStrip)
    add_subdirectory(plugins/EchoDeck)
    add_subdirectory(plugins/WaterVerb)
    add_subdirectory(plugins/MasterStrip)
endif()

if(ANALOG_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)

    if(ANALOG_BUILD_PLUGINS)
        add_subdirectory(tests/plugin)
    endif()
endif()
