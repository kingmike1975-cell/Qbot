cmake_minimum_required(VERSION 3.22)

set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "Oldest macOS supported")
set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "Universal binary")

# Windows: carry the Microsoft C++ runtime inside the plug-in, so nothing else needs installing
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

project(Qbot VERSION 1.0.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(MSVC)
    add_compile_options(/utf-8 /bigobj)
endif()
option(QBOT_TESTS "Build the test program" OFF)

# Point JUCE_DIR_LOCAL at an existing checkout to skip the download.
set(JUCE_DIR_LOCAL "" CACHE PATH "Path to a JUCE checkout")
if(JUCE_DIR_LOCAL)
    add_subdirectory("${JUCE_DIR_LOCAL}" juce EXCLUDE_FROM_ALL)
else()
    include(FetchContent)
    FetchContent_Declare(JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG 9.0.7
        GIT_SHALLOW TRUE)
    FetchContent_MakeAvailable(JUCE)
endif()

juce_add_plugin(Qbot
    COMPANY_NAME "Qbot Audio"
    BUNDLE_ID com.qbotaudio.qbot
    PLUGIN_MANUFACTURER_CODE Qbta
    PLUGIN_CODE Qbt1
    FORMATS VST3 Standalone
    PRODUCT_NAME "Qbot"
    VST3_CATEGORIES Fx EQ Mastering
    MICROPHONE_PERMISSION_ENABLED TRUE
    MICROPHONE_PERMISSION_TEXT "The standalone app needs an input to equalise."
    COPY_PLUGIN_AFTER_BUILD FALSE)

juce_add_binary_data(QbotData SOURCES
    Assets/QbotVector-Regular.ttf
    Assets/QbotVector-Bold.ttf)

target_sources(Qbot PRIVATE
    Source/Processor.cpp
    Source/Display.cpp
    Source/Scope.cpp
    Source/Panels.cpp
    Source/Pages.cpp
    Source/Editor.cpp)

target_compile_definitions(Qbot PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0)

target_link_libraries(Qbot
    PRIVATE QbotData juce::juce_audio_utils juce::juce_dsp
    PUBLIC juce::juce_recommended_config_flags)

if(QBOT_TESTS)
    juce_add_console_app(QbotTests PRODUCT_NAME "QbotTests")
    target_sources(QbotTests PRIVATE Tests/Tests.cpp)
    target_include_directories(QbotTests PRIVATE Source
        $<TARGET_PROPERTY:Qbot,INCLUDE_DIRECTORIES>)
    target_compile_definitions(QbotTests PRIVATE
        $<TARGET_PROPERTY:Qbot,COMPILE_DEFINITIONS>)
    target_link_libraries(QbotTests PRIVATE Qbot QbotData)
    if(MSVC) # the tests keep whole plug-ins on the stack; Windows gives only 1 MB by default
        target_link_options(QbotTests PRIVATE /STACK:8388608)
    endif()
endif()
