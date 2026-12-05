cmake_minimum_required(VERSION 3.22)

project(GLIS VERSION 0.5.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "Minimum macOS version")
set(CMAKE_POSITION_INDEPENDENT_CODE ON)
if(MSVC)
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()

option(GLIS_BUILD_TESTS "Build the tests" ON)
option(GLIS_BUILD_PLUGIN "Build the plugin itself" ON)
option(GLIS_LTO "Link-time optimisation for the plugin (off makes quick local builds)" ON)
set(JUCE_SOURCE_DIR "" CACHE PATH "Optional path to a local JUCE checkout. Leave empty to download JUCE 8 automatically.")

if(JUCE_SOURCE_DIR)
    add_subdirectory(${JUCE_SOURCE_DIR} JUCE)
else()
    include(FetchContent)
    FetchContent_Declare(JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG 8.0.10
        GIT_SHALLOW TRUE)
    FetchContent_MakeAvailable(JUCE)
endif()

set(GLIS_DSP_SOURCES Source/dsp/Engine.cpp Source/dsp/Bounce.cpp)

if(GLIS_BUILD_PLUGIN)
    set(GLIS_FORMATS VST3 Standalone)
    if(APPLE)
        list(APPEND GLIS_FORMATS AU)
    endif()

    juce_add_plugin(GLIS
        PRODUCT_NAME "GLIS"
        COMPANY_NAME "McEastlandAudio"
        BUNDLE_ID com.mceastlandaudio.glis
        PLUGIN_MANUFACTURER_CODE McEm
        PLUGIN_CODE Gls1
        FORMATS ${GLIS_FORMATS}
        IS_SYNTH FALSE
        NEEDS_MIDI_INPUT TRUE
        NEEDS_MIDI_OUTPUT FALSE
        IS_MIDI_EFFECT FALSE
        EDITOR_WANTS_KEYBOARD_FOCUS FALSE
        MICROPHONE_PERMISSION_ENABLED TRUE
        MICROPHONE_PERMISSION_TEXT "GLIS listens to your audio input so it can bend, chop and spin it in time."
        VST3_CATEGORIES Fx
        AU_MAIN_TYPE kAudioUnitType_MusicEffect
        ICON_BIG Resources/icon/GLIS-icon-1024.png
        ICON_SMALL Resources/icon/GLIS-icon-256.png
        COPY_PLUGIN_AFTER_BUILD FALSE)

    # Inter typeface (SIL Open Font License, see Resources/fonts/OFL.txt), embedded so GLIS looks the same on every computer.
    juce_add_binary_data(GlisFonts SOURCES
        Resources/fonts/Inter-Light.otf
        Resources/fonts/Inter-Regular.otf
        Resources/fonts/Inter-Medium.otf
        Resources/fonts/Inter-Bold.otf
        Resources/fonts/Inter-ExtraBold.otf
        Resources/fonts/InterDisplay-Black.otf)

    target_sources(GLIS PRIVATE
        ${GLIS_DSP_SOURCES}
        Source/PluginProcessor.cpp
        Source/PluginEditor.cpp
        Source/gui/GlisLookAndFeel.cpp
        Source/gui/Widgets.cpp
        Source/gui/TimeLane.cpp
        Source/gui/Panels.cpp
        Source/gui/PresetBar.cpp
        Source/gui/AboutSplash.cpp)

    target_include_directories(GLIS PRIVATE Source)

    target_compile_definitions(GLIS PUBLIC
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_VST3_CAN_REPLACE_VST2=0
        JUCE_DISPLAY_SPLASH_SCREEN=0)

    target_link_libraries(GLIS
        PRIVATE
            GlisFonts
            juce::juce_audio_utils
            juce::juce_audio_formats
            juce::juce_dsp
        PUBLIC
            juce::juce_recommended_config_flags
            juce::juce_recommended_warning_flags)
    if(GLIS_LTO)
        target_link_libraries(GLIS PUBLIC juce::juce_recommended_lto_flags)
    endif()
endif()

if(GLIS_BUILD_TESTS)
    enable_testing()
    juce_add_console_app(GlisDspTests PRODUCT_NAME "GlisDspTests")
    target_sources(GlisDspTests PRIVATE Tests/DspTests.cpp ${GLIS_DSP_SOURCES})
    target_include_directories(GlisDspTests PRIVATE Source)
    target_compile_definitions(GlisDspTests PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_STANDALONE_APPLICATION=1)
    target_link_libraries(GlisDspTests PRIVATE juce::juce_audio_basics juce::juce_audio_formats juce::juce_dsp
        juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)
    if(MSVC)
        # The tests keep many engines on main's stack; Windows only gives a 1 MB stack by default.
        target_link_options(GlisDspTests PRIVATE /STACK:16777216)
    endif()
    add_test(NAME GlisDspTests COMMAND GlisDspTests)

    if(GLIS_BUILD_PLUGIN)
        # Loads the built VST3 the way a DAW does (scan, instantiate, process, automate, save/restore, open editor).
        juce_add_console_app(GlisHostTest PRODUCT_NAME "GlisHostTest")
        target_sources(GlisHostTest PRIVATE Tests/HostTest.cpp)
        target_include_directories(GlisHostTest PRIVATE Source)
        target_compile_definitions(GlisHostTest PRIVATE JUCE_PLUGINHOST_VST3=1 JUCE_MODAL_LOOPS_PERMITTED=1 JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
        target_link_libraries(GlisHostTest PRIVATE juce::juce_audio_processors juce::juce_audio_formats juce::juce_gui_basics
            juce::juce_recommended_config_flags)

        # Opens GLIS in a window playing a loop through it, to look at the screen without a DAW.
        juce_add_console_app(GlisUiPreview PRODUCT_NAME "GlisUiPreview")
        target_sources(GlisUiPreview PRIVATE Tests/UiPreview.cpp)
        target_include_directories(GlisUiPreview PRIVATE Source)
        target_compile_definitions(GlisUiPreview PRIVATE JUCE_PLUGINHOST_VST3=1 JUCE_MODAL_LOOPS_PERMITTED=1 JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
        target_link_libraries(GlisUiPreview PRIVATE juce::juce_audio_processors juce::juce_gui_basics
            juce::juce_recommended_config_flags)
    endif()
endif()
