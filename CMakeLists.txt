# SPDX-License-Identifier: GPL-3.0-or-later
# RandomScreensaver - Copyright (C) 2026 Markus Debus
#
# Build file for Visual Studio (MSVC) and MinGW-w64.
# The result is RandomScreensaver.scr (a Windows GUI executable with the
# .scr extension). See README.md for build instructions.

cmake_minimum_required(VERSION 3.20)

project(RandomScreensaver VERSION 1.4.2 LANGUAGES CXX RC)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_executable(RandomScreensaver WIN32
    src/main.cpp
    src/Common.cpp
    src/Lang.cpp
    src/Settings.cpp
    src/ScreensaverList.cpp
    src/ChildSaver.cpp
    src/SaverModes.cpp
    src/ConfigDialog.cpp
    res/RandomScreensaver.rc
)

# Screensavers are executables with the extension .scr.
set_target_properties(RandomScreensaver PROPERTIES SUFFIX ".scr")

# res/ holds resource.h and version.h (used by C++ and the resource compiler).
target_include_directories(RandomScreensaver PRIVATE res src)

target_compile_definitions(RandomScreensaver PRIVATE
    UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX
    _WIN32_WINNT=0x0A00 WINVER=0x0A00)

target_link_libraries(RandomScreensaver PRIVATE comctl32 shell32 user32 gdi32 advapi32)

if(MSVC)
    target_compile_options(RandomScreensaver PRIVATE /W4 /utf-8 /permissive-)
    # The manifest is embedded via the .rc file; no second one from the linker.
    target_link_options(RandomScreensaver PRIVATE /MANIFEST:NO)
    # Static C/C++ runtime: no Visual C++ Redistributable needed.
    set_property(TARGET RandomScreensaver PROPERTY
        MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
else()
    target_compile_options(RandomScreensaver PRIVATE -Wall -Wextra)
    target_link_options(RandomScreensaver PRIVATE -municode -static -static-libgcc -static-libstdc++)
endif()
