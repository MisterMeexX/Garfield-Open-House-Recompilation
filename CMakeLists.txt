cmake_minimum_required(VERSION 3.25)
project(garfield_recomp VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# Gemeinsame Compiler-Einstellungen: Warnungen sind Fehler.
add_library(garfield_options INTERFACE)
if(MSVC)
    target_compile_options(garfield_options INTERFACE /W4 /WX /permissive- /utf-8)
else()
    target_compile_options(garfield_options INTERFACE -Wall -Wextra -Wpedantic -Werror)
endif()

add_subdirectory(src)
add_subdirectory(apps/inspect)
if(WIN32)
    add_subdirectory(apps/common)  # Direct3D 11, XAudio2
    add_subdirectory(apps/viewer)
    add_subdirectory(apps/game)
endif()

include(CTest)
if(BUILD_TESTING)
    add_subdirectory(tests)
endif()
