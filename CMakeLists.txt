cmake_minimum_required(VERSION 3.21)
project(BemfaPlugin LANGUAGES CXX RC)

if(NOT WIN32 OR NOT MSVC)
    message(FATAL_ERROR "Use the Microsoft C++ toolchain for the TrafficMonitor ABI.")
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
set(TRAFFICMONITOR_SDK_DIR "" CACHE PATH "Directory containing PluginInterface.h (optional, for offline builds)")
if(NOT TRAFFICMONITOR_SDK_DIR)
    set(TRAFFICMONITOR_SDK_DIR "${CMAKE_CURRENT_BINARY_DIR}/sdk")
    set(sdk_header "${TRAFFICMONITOR_SDK_DIR}/PluginInterface.h")
    set(sdk_hash E11A2C07B7E49483779ED9A210702A8307AC336ABB879F62BFBD3AAF3342289C)
    if(EXISTS "${sdk_header}")
        file(SHA256 "${sdk_header}" existing_hash)
        string(TOUPPER "${existing_hash}" existing_hash)
    endif()
    if(NOT existing_hash STREQUAL sdk_hash)
        file(DOWNLOAD "https://raw.githubusercontent.com/zhongyang219/TrafficMonitor/930f17533d6098989ebad62f210aa97d75ef174b/include/PluginInterface.h"
            "${sdk_header}" TLS_VERIFY ON EXPECTED_HASH SHA256=${sdk_hash} TIMEOUT 30)
    endif()
endif()

add_library(BemfaPlugin SHARED
    src/trafficmonitor/plugin.cpp
    src/bemfa/service.cpp
    src/localdevice/computer/computer.cpp
    src/localdevice/lxmusic/lxmusic.cpp
    src/ui/dialogs.rc)
target_include_directories(BemfaPlugin PRIVATE "${TRAFFICMONITOR_SDK_DIR}")
target_compile_definitions(BemfaPlugin PRIVATE UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)
target_compile_options(BemfaPlugin PRIVATE "$<$<COMPILE_LANGUAGE:CXX>:/utf-8;/W4;/wd4100>")
target_link_libraries(BemfaPlugin PRIVATE ws2_32 ole32 winhttp)

include(CTest)
if(BUILD_TESTING)
    add_executable(protocol_test tests/protocol_test.cpp)
    add_test(NAME protocol COMMAND protocol_test)
    add_executable(plugin_test tests/plugin_test.cpp)
    target_include_directories(plugin_test PRIVATE "${TRAFFICMONITOR_SDK_DIR}")
    target_compile_definitions(plugin_test PRIVATE NOMINMAX)
    target_compile_options(plugin_test PRIVATE /utf-8)
    add_test(NAME plugin_options COMMAND plugin_test "$<TARGET_FILE:BemfaPlugin>")
    set_tests_properties(plugin_options PROPERTIES TIMEOUT 15)
endif()