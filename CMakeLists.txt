cmake_minimum_required(VERSION 3.21)

project(MSSPlayer
    VERSION 2.3.9
    DESCRIPTION "MSS Player - native offline media player"
    LANGUAGES C CXX)

list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/cmake")

include(MssOptions)
include(MssCompilerWarnings)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

if(MSVC)
    add_compile_definitions(_CRT_SECURE_NO_WARNINGS NOMINMAX WIN32_LEAN_AND_MEAN UNICODE _UNICODE)
endif()

set(MSS_VERSION_MAJOR ${PROJECT_VERSION_MAJOR})
set(MSS_VERSION_MINOR ${PROJECT_VERSION_MINOR})
set(MSS_VERSION_PATCH ${PROJECT_VERSION_PATCH})
set(MSS_VERSION_STRING "${PROJECT_VERSION}")
configure_file(cmake/Version.h.in "${CMAKE_BINARY_DIR}/generated/mss/Version.h" @ONLY)
if(WIN32)
    # The .ico is compiled into the executable as IDI_APPICON, so Explorer, the
    # taskbar and any shortcut show the player instead of a blank sheet.
    set(MSS_APP_ICON "${CMAKE_CURRENT_SOURCE_DIR}/packaging/windows/mss-player.ico")
    configure_file(cmake/WindowsApp.rc.in "${CMAKE_BINARY_DIR}/generated/mss-player.rc" @ONLY)
endif()

add_library(mss_sqlite STATIC third_party/sqlite/sqlite3.c)
target_include_directories(mss_sqlite SYSTEM PUBLIC third_party/sqlite)
target_compile_definitions(mss_sqlite PRIVATE
    SQLITE_THREADSAFE=1
    SQLITE_DEFAULT_MEMSTATUS=0
    SQLITE_OMIT_DEPRECATED
    SQLITE_OMIT_LOAD_EXTENSION
    SQLITE_DQS=0
    SQLITE_ENABLE_FTS5
    SQLITE_ENABLE_COLUMN_METADATA)
if(NOT MSVC)
    target_compile_options(mss_sqlite PRIVATE -w)
endif()

file(GLOB_RECURSE MSS_CORE_SOURCES CONFIGURE_DEPENDS
    src/core/*.cpp
    src/media/*.cpp
    src/subtitle/*.cpp
    src/library/*.cpp
    src/adaptive/*.cpp
    src/settings/*.cpp
    src/platform/*.cpp
    src/net/*.cpp
    src/plugins/*.cpp)

add_library(mss_core STATIC ${MSS_CORE_SOURCES})
target_include_directories(mss_core PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
    $<BUILD_INTERFACE:${CMAKE_CURRENT_BINARY_DIR}/generated>
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/third_party/mpv/include>)
target_link_libraries(mss_core PUBLIC mss_sqlite)
find_package(Threads REQUIRED)
target_link_libraries(mss_core PUBLIC Threads::Threads)
target_compile_definitions(mss_core PUBLIC
    MSS_VERSION_STRING="${MSS_VERSION_STRING}"
    MSS_APP_ID="com.mss.player")
if(WIN32)
    target_link_libraries(mss_core PUBLIC dxgi dwmapi shlwapi version)
else()
    target_link_libraries(mss_core PUBLIC ${CMAKE_DL_LIBS})
endif()
mss_set_warnings(mss_core)

if(MSS_BUILD_APP)
    include(MssQt)
endif()

if(MSS_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()

include(MssPackaging)
