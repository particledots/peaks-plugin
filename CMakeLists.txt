cmake_minimum_required(VERSION 3.22)

# macOS build settings. These must be set before project().
# Universal binary (Apple Silicon + Intel) so the same build runs on the M4 Mac mini
# and on the Intel Mac. Deployment target 11.0 = macOS Big Sur or newer.
if(APPLE)
    set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "Build for Apple Silicon and Intel")
    set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "Minimum macOS version")
endif()

# The version is the plugin's version in Logic. Raise it with every milestone: macOS and Logic cache a plugin's
# details and only refresh them when the installed version goes up.
project(UnofficialPeaks VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

option(UPK_BUILD_PLUGIN "Build the AU/VST3 plugins (needs JUCE)" ON)
option(UPK_BUILD_TESTS  "Build the engine tests and the comparison with the firmware" ON)
option(UPK_BUILD_CHECK  "Build UpkCheck, the host-less test of the plugin layer (needs JUCE)" OFF)

if(UPK_BUILD_TESTS)
    enable_testing()
endif()

# 1) The engine: plain C++, no plugin framework, reusable for later plugins.
add_subdirectory(engine)

# 2) The plugin wrappers, controls and panel (JUCE).
if(UPK_BUILD_PLUGIN OR UPK_BUILD_CHECK)
    include(FetchContent)
    FetchContent_Declare(
        JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG        8.0.17-security
        GIT_SHALLOW    TRUE
    )
    FetchContent_MakeAvailable(JUCE)
    # The panel's fonts (built into the plugin so it looks and measures the same on every Mac and in the check).
    juce_add_binary_data(UpkFonts
        HEADER_NAME UpkFontData.h
        NAMESPACE   UpkFontData
        SOURCES
            plugin/Fonts/SpaceGrotesk-Regular.ttf
            plugin/Fonts/SpaceGrotesk-Medium.ttf
            plugin/Fonts/Marcellus-Regular.ttf
    )
    if(UPK_BUILD_PLUGIN)
        add_subdirectory(plugin)
    endif()
endif()

# 3) The checks.
if(UPK_BUILD_TESTS OR UPK_BUILD_CHECK)
    add_subdirectory(check)
endif()
