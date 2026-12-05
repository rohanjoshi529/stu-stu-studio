# Stu-Stu-Studio — 3D mix visualizer audio plugin. Designed by R.J.
#
# One plugin target with two modes (Track / Master). Code is split into:
#   Source/Shared  — processor, editor shell, branding, theme, window sizing
#   Source/Track   — Track-mode UI and per-track Volume/Pan
#   Source/Master  — Master-mode UI and the 3D stage (Source/Master/Stage)
#
# JUCE is downloaded automatically with FetchContent. To use a JUCE copy that
# is already on disk (the GitHub Actions workflow does this to cache it), pass
#   -DFETCHCONTENT_SOURCE_DIR_JUCE=/path/to/JUCE

cmake_minimum_required(VERSION 3.22)

project(StuStuStudio VERSION 1.2.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Windows: link the C++ runtime statically so users never need to install a
# "Visual C++ Redistributable" to load the plugin.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

# macOS (future): universal binary, reasonable minimum OS.
set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "")
set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "")

#-------------------------------------------------------------------------------
# JUCE (version is kept in one place: cmake/juce-version.txt)
file(STRINGS "${CMAKE_CURRENT_SOURCE_DIR}/cmake/juce-version.txt" STU_JUCE_GIT_TAG LIMIT_COUNT 1)
string(STRIP "${STU_JUCE_GIT_TAG}" STU_JUCE_GIT_TAG)

include(FetchContent)
FetchContent_Declare(JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG        ${STU_JUCE_GIT_TAG}
    GIT_SHALLOW    TRUE
    GIT_PROGRESS   TRUE)
FetchContent_MakeAvailable(JUCE)

#-------------------------------------------------------------------------------
# The plugin
juce_add_plugin(StuStuStudio
    PRODUCT_NAME                "Stu-Stu-Studio"
    COMPANY_NAME                "R.J."
    BUNDLE_ID                   com.rj.stustustudio
    DESCRIPTION                 "3D mix visualizer - Designed by R.J."
    VERSION                     ${PROJECT_VERSION}
    PLUGIN_MANUFACTURER_CODE    Rjay
    PLUGIN_CODE                 Stu3
    FORMATS                     VST3 Standalone
    IS_SYNTH                    FALSE
    NEEDS_MIDI_INPUT            FALSE
    NEEDS_MIDI_OUTPUT           FALSE
    IS_MIDI_EFFECT              FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    VST3_CATEGORIES             Fx Analyzer
    AU_MAIN_TYPE                kAudioUnitType_Effect
    COPY_PLUGIN_AFTER_BUILD     FALSE)

# Every source file of the plug-in (also compiled into the plug-in tests).
set(STU_PLUGIN_SOURCES
    Source/Shared/PluginProcessor.cpp
    Source/Shared/PluginEditor.cpp
    Source/Shared/HeaderBar.cpp
    Source/Shared/AboutOverlay.cpp
    Source/Shared/HelpOverlay.cpp
    Source/Shared/Screenshot.cpp
    Source/Shared/ImageClipboard.cpp
    Source/Shared/ScreenshotFeedback.cpp
    Source/Shared/Theme.cpp
    Source/Shared/WindowSizing.cpp
    Source/Track/TrackView.cpp
    Source/Track/TrackWidgets.cpp
    Source/Shared/Meters/LevelAnalyzer.cpp
    Source/Shared/Readout.cpp
    Source/Shared/Link/SharedMemory.cpp
    Source/Shared/Link/LinkHub.cpp
    Source/Shared/Link/TrackLink.cpp
    Source/Shared/Link/LinkReader.cpp
    Source/Master/MasterView.cpp
    Source/Master/History.cpp
    Source/Master/ReplayBar.cpp
    Source/Master/MasterStrip.cpp
    Source/Master/ToolsBar.cpp
    Source/Master/SettingsPanel.cpp
    Source/Master/TrackList.cpp
    Source/Master/Stage/StageModel.cpp
    Source/Master/Stage/StageRenderer.cpp
    Source/Master/Stage/StageView.cpp)

target_sources(StuStuStudio PRIVATE ${STU_PLUGIN_SOURCES})

target_include_directories(StuStuStudio PRIVATE Source)

target_compile_definitions(StuStuStudio PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_STRICT_REFCOUNTEDPOINTER=1
    STU_JUCE_VERSION_STRING="${STU_JUCE_GIT_TAG}")

target_link_libraries(StuStuStudio
    PRIVATE
        juce::juce_audio_utils
        juce::juce_opengl
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

if(MSVC)
    # Compile source files in parallel inside the single Visual Studio project.
    target_compile_options(StuStuStudio PRIVATE /MP)
endif()

#-------------------------------------------------------------------------------
# Unit tests (console program; run by the GitHub Actions workflow)
option(STU_BUILD_TESTS "Build the unit tests" ON)

if(STU_BUILD_TESTS)
    juce_add_console_app(StuStuStudioTests PRODUCT_NAME "StuStuStudioTests")

    target_sources(StuStuStudioTests PRIVATE
        Tests/TestMain.cpp
        Tests/TrackMeasurementTests.cpp
        Tests/LinkTests.cpp
        Tests/MixMeasurementTests.cpp
        Tests/StageTests.cpp
        Tests/MixToolsTests.cpp
        Tests/HistoryTests.cpp
        Source/Master/History.cpp
        Source/Master/Stage/StageModel.cpp
        Source/Shared/Meters/LevelAnalyzer.cpp
        Source/Shared/Link/SharedMemory.cpp
        Source/Shared/Link/LinkHub.cpp
        Source/Shared/Link/TrackLink.cpp
        Source/Shared/Link/LinkReader.cpp)

    target_include_directories(StuStuStudioTests PRIVATE Source)
    target_compile_definitions(StuStuStudioTests PRIVATE JUCE_USE_CURL=0 JUCE_WEB_BROWSER=0)

    target_link_libraries(StuStuStudioTests
        PRIVATE
            juce::juce_core
            juce::juce_audio_basics
        PUBLIC
            juce::juce_recommended_config_flags
            juce::juce_recommended_warning_flags)

    if(MSVC)
        target_compile_options(StuStuStudioTests PRIVATE /MP)
    endif()
endif()

#-------------------------------------------------------------------------------
# Plug-in tests: the whole plug-in (processor + editor) driven like a DAW would:
# CPU use, sample-rate / buffer-size changes, offline render, save/reload, many tracks.
if(STU_BUILD_TESTS)
    juce_add_console_app(StuStuStudioPluginTests PRODUCT_NAME "StuStuStudioPluginTests")

    target_sources(StuStuStudioPluginTests PRIVATE
        Tests/PluginTestMain.cpp
        Tests/PluginTests.cpp
        Tests/ScreenshotTests.cpp
        Tests/ReplayTests.cpp
        ${STU_PLUGIN_SOURCES})

    target_include_directories(StuStuStudioPluginTests PRIVATE Source)
    target_compile_definitions(StuStuStudioPluginTests PRIVATE
        JUCE_USE_CURL=0
        JUCE_WEB_BROWSER=0
        JUCE_STRICT_REFCOUNTEDPOINTER=1
        JUCE_MODAL_LOOPS_PERMITTED=1
        JucePlugin_Name="Stu-Stu-Studio"
        JucePlugin_VersionString="${PROJECT_VERSION}"
        STU_JUCE_VERSION_STRING="${STU_JUCE_GIT_TAG}")

    target_link_libraries(StuStuStudioPluginTests
        PRIVATE
            juce::juce_audio_utils
            juce::juce_opengl
        PUBLIC
            juce::juce_recommended_config_flags
            juce::juce_recommended_warning_flags)

    if(MSVC)
        target_compile_options(StuStuStudioPluginTests PRIVATE /MP)
    endif()

    if(UNIX AND NOT APPLE)
        target_link_libraries(StuStuStudioPluginTests PRIVATE rt)
    endif()
endif()

#-------------------------------------------------------------------------------
# StuSim: a small app that pretends to be 24 tracks (for developing the Master view)
juce_add_gui_app(StuSim PRODUCT_NAME "StuSim" COMPANY_NAME "R.J." BUNDLE_ID com.rj.stusim)

target_sources(StuSim PRIVATE
    Source/StuSim/StuSimMain.cpp
    Source/StuSim/SimTracks.cpp
    Source/Shared/Theme.cpp
    Source/Shared/Link/SharedMemory.cpp
    Source/Shared/Link/LinkHub.cpp
    Source/Shared/Link/TrackLink.cpp)

target_include_directories(StuSim PRIVATE Source)
target_compile_definitions(StuSim PRIVATE
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_APPLICATION_NAME_STRING="StuSim"
    JUCE_APPLICATION_VERSION_STRING="${PROJECT_VERSION}"
    JucePlugin_VersionString="${PROJECT_VERSION}")

target_link_libraries(StuSim
    PRIVATE
        juce::juce_gui_basics
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

if(MSVC)
    target_compile_options(StuSim PRIVATE /MP)
endif()

# POSIX shared memory needs librt on older Linux systems (harmless elsewhere).
if(UNIX AND NOT APPLE)
    target_link_libraries(StuStuStudio PRIVATE rt)
    target_link_libraries(StuSim PRIVATE rt)
    if(STU_BUILD_TESTS)
        target_link_libraries(StuStuStudioTests PRIVATE rt)
    endif()
endif()
