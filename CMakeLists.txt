cmake_minimum_required(VERSION 4.2.0)

# ゲームを Build の起点とし、Engine の実行 Target はこの Project に取り込まない
project(CueGame LANGUAGES CXX)

if(NOT DEFINED CUE_ENGINE_ROOT OR CUE_ENGINE_ROOT STREQUAL "")
    message(FATAL_ERROR "Select the Engine SDK in CueEditor, or set CUE_ENGINE_ROOT in a local CMake preset")
endif()

# Editor からの指定を優先し、単独利用では曖昧でない一つの Project だけを選ぶ
if(NOT DEFINED CUE_GAME_PROJECT OR CUE_GAME_PROJECT STREQUAL "")
    file(GLOB taskProjectFiles "${CMAKE_CURRENT_SOURCE_DIR}/*.cueproj")
    get_filename_component(taskFolder "${CMAKE_CURRENT_SOURCE_DIR}" NAME)
    if(NOT taskProjectFiles AND taskFolder STREQUAL "Assets")
        file(GLOB taskProjectFiles "${CMAKE_CURRENT_SOURCE_DIR}/../*.cueproj")
    endif()
    list(LENGTH taskProjectFiles taskProjectCount)
    if(NOT taskProjectCount EQUAL 1)
        message(FATAL_ERROR "Set CUE_GAME_PROJECT when the game folder does not contain exactly one .cueproj")
    endif()
    list(GET taskProjectFiles 0 CUE_GAME_PROJECT)
endif()

include("${CUE_ENGINE_ROOT}/cmake/CueGameSdk.cmake")
cue_add_standalone_game_project("${CUE_GAME_PROJECT}")

# 製品へのリンクは行わず、明示した時だけ検証用プログラムを作る
if(WIN32 AND TARGET Cue.GameRuntime AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/Tests/StorageChecks.cpp")
    add_executable(AfterglowStorageChecks EXCLUDE_FROM_ALL Tests/StorageChecks.cpp)
    target_link_libraries(AfterglowStorageChecks PRIVATE Cue.GameRuntime Cue.Foundation.Windows Cue.Platform.Windows)
    target_compile_options(AfterglowStorageChecks PRIVATE /utf-8 /W4)
    set_target_properties(AfterglowStorageChecks PROPERTIES
        RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/Checks")
endif()
