# Copyright 2025 souleid
#
# Desktop build of Layer1 (static library), its smoke test, the console
# sample, and the C API shared library used by the Unity wrapper.
#
#   cmake -S . -B build -A x64
#   cmake --build build --config Release
#   build/Release/cs_smoke.exe
#
# Android / iOS keep their own scripts under android/ and ios/.
cmake_minimum_required(VERSION 3.20)
project(CornerStoneSDK CXX)

set(CMAKE_CXX_STANDARD 14)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

option(CS_BUILD_SAMPLES "Build smoke test and console sample" ON)
option(CS_BUILD_C_API "Build the C API shared library (Unity)" ON)

# Unreal links the CRT dynamically (/MD); Layer1 must match it.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL")

file(GLOB_RECURSE CS_SOURCES CONFIGURE_DEPENDS
  "${CMAKE_CURRENT_SOURCE_DIR}/src/*.cpp")
list(REMOVE_ITEM CS_SOURCES "${CMAKE_CURRENT_SOURCE_DIR}/src/main.cpp")

add_library(cornerstone STATIC ${CS_SOURCES})
target_include_directories(cornerstone PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
set_target_properties(cornerstone PROPERTIES
  OUTPUT_NAME "CornerStoneSDK"
  POSITION_INDEPENDENT_CODE ON)

if(WIN32)
  set(CS_CURL_DIR "${CMAKE_CURRENT_SOURCE_DIR}/external/libcurl")
  set(CS_CURL_LIB "${CS_CURL_DIR}/lib/Win64/Release")
  target_include_directories(cornerstone PUBLIC "${CS_CURL_DIR}/include")
  target_compile_definitions(cornerstone PUBLIC CURL_STATICLIB)
  target_link_libraries(cornerstone PUBLIC
    "${CS_CURL_LIB}/libcurl.lib"
    "${CS_CURL_LIB}/libssl.lib"
    "${CS_CURL_LIB}/libcrypto.lib"
    "${CS_CURL_LIB}/nghttp2.lib"
    "${CS_CURL_LIB}/zlibstatic.lib"
    ws2_32 crypt32 wldap32 normaliz bcrypt advapi32 user32)
else()
  find_package(CURL REQUIRED)
  find_package(Threads REQUIRED)
  target_link_libraries(cornerstone PUBLIC CURL::libcurl Threads::Threads)
endif()

if(CS_BUILD_SAMPLES)
  add_executable(cs_smoke src/main.cpp)
  target_link_libraries(cs_smoke PRIVATE cornerstone)

  add_executable(cs_console_download samples/console_download/main.cpp)
  target_link_libraries(cs_console_download PRIVATE cornerstone)
endif()

if(CS_BUILD_C_API)
  add_library(CornerStoneSDK_CAPI SHARED unity/cornerstone_c_api.cpp)
  target_link_libraries(CornerStoneSDK_CAPI PRIVATE cornerstone)
  set_target_properties(CornerStoneSDK_CAPI PROPERTIES
    OUTPUT_NAME "CornerStoneSDK"
    ARCHIVE_OUTPUT_NAME "CornerStoneSDK_CAPI"
    CXX_VISIBILITY_PRESET hidden)
endif()
