cmake_minimum_required(VERSION 3.25)

project(LibertyEQ VERSION 1.0.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Steinberg VST3 SDK, MIT licensed (v3.8.x). No other plugin or UI framework is used.
# To build offline, point at a local checkout:
#   cmake -B build -DFETCHCONTENT_SOURCE_DIR_VST3SDK=C:/path/to/vst3sdk
set(SMTG_ENABLE_VST3_PLUGIN_EXAMPLES OFF CACHE BOOL "" FORCE)
set(SMTG_ENABLE_VST3_HOSTING_EXAMPLES OFF CACHE BOOL "" FORCE)
set(SMTG_ENABLE_VSTGUI_SUPPORT OFF CACHE BOOL "" FORCE)
set(SMTG_CREATE_PLUGIN_LINK OFF CACHE BOOL "" FORCE)

include(FetchContent)
FetchContent_Declare(
    vst3sdk
    GIT_REPOSITORY https://github.com/steinbergmedia/vst3sdk.git
    GIT_TAG v3.8.1_build_84
    GIT_SHALLOW ON
    GIT_SUBMODULES base cmake pluginterfaces public.sdk
)
FetchContent_MakeAvailable(vst3sdk)

# The SDK sets this only in its own scope. smtg_add_vst3plugin needs it to add the
# platform entry point (dllmain.cpp on Windows), so set it here too.
set(public_sdk_SOURCE_DIR ${vst3sdk_SOURCE_DIR}/public.sdk)

add_subdirectory(shared)
add_subdirectory(plugins/EQ)
