# --- Custard Engine header v1 ---
# File: CMakeLists.txt
# Author: Nigel
# Created: 2026-12-31
# Modified: 2026-12-31
# Copyright: © 2026 Coding Custard Studios
# SHA-256: 16079eae464c0a21884dcb3420ea5c618c30a384baab64b9e64ba666e0445117
# --- End Custard Engine header ---

# CMake reads this file when Nigel configures the project in Visual Studio
# or PowerShell. It sets the compiler rules shared by all future engine
# targets. CMakePresets.json selects the toolchain and build directory.
# HostTopology, LogDiagnostic and WindowLifecycle build standalone engine
# diagnostics. Only WindowLifecycle needs a local SDL3 development package.
cmake_minimum_required(VERSION 4.2)
project(CustardEngine LANGUAGES CXX)

# Require C++20 rather than silently falling back to an older standard.
# Keep compiler-specific language extensions off for our own targets.
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Keep executables, DLLs and linker symbols together. The compiler and
# configuration prevent an MSVC build from overwriting a Clang build.
# CMake's generated projects and caches stay under Engine/Saved/CMake.
set(CUSTARD_BINARIES "${CMAKE_CURRENT_SOURCE_DIR}/Engine/Binaries/Win64/${CMAKE_CXX_COMPILER_ID}/$<CONFIG>")
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CUSTARD_BINARIES}")
set(CMAKE_PDB_OUTPUT_DIRECTORY "${CUSTARD_BINARIES}")

# Embed Debug symbols in object files (/Z7). The default /Zi failed with
# C1902 here. The linker still builds a PDB for Visual Studio breakpoints.
if(MSVC)
    set(CMAKE_MSVC_DEBUG_INFORMATION_FORMAT "$<$<CONFIG:Debug>:Embedded>")
endif()

add_executable(HostTopology
    Engine/Programs/HostTopology.cpp
    Engine/Source/Platform/HostInfo.cpp
    Engine/Source/Platform/HostInfo.h
    Engine/Source/Platform/TopologyRecords.h
)
target_include_directories(HostTopology PRIVATE Engine/Source)

add_executable(LogDiagnostic
    Engine/Programs/LogDiagnostic.cpp
    Engine/Source/Core/C_Log.cpp
    Engine/Source/Core/C_Log.h
    Engine/Source/Platform/LogOutput.cpp
    Engine/Source/Platform/LogOutput.h
)
target_include_directories(LogDiagnostic PRIVATE Engine/Source)
target_compile_definitions(LogDiagnostic PRIVATE "$<$<CONFIG:Debug>:CUSTARD_DEBUG_LOGS>")

# Honour an existing CMake package first. The final search path is the
# pinned VC development archive extracted locally as described in Build.md.
find_package(SDL3 3.2 CONFIG QUIET
    PATHS "${CMAKE_CURRENT_SOURCE_DIR}/Engine/Saved/SDL3/SDL3-3.2.30/cmake"
)
if(SDL3_FOUND AND TARGET SDL3::SDL3)
    message(STATUS "WindowLifecycle uses SDL ${SDL3_VERSION} from ${SDL3_DIR}")
    add_executable(WindowLifecycle
        Engine/Programs/WindowLifecycle.cpp
        Engine/Source/Platform/Window.cpp
        Engine/Source/Platform/Window.h
    )
    target_include_directories(WindowLifecycle PRIVATE Engine/Source)
    target_link_libraries(WindowLifecycle PRIVATE SDL3::SDL3)
    get_target_property(sdl_type SDL3::SDL3 TYPE)
    if(sdl_type STREQUAL "SHARED_LIBRARY")
        # The imported target selects the runtime that matches the link library.
        add_custom_command(TARGET WindowLifecycle POST_BUILD
            COMMAND "${CMAKE_COMMAND}" -E copy_if_different
                "$<TARGET_FILE:SDL3::SDL3>" "$<TARGET_FILE_DIR:WindowLifecycle>"
            VERBATIM
        )
    endif()
else()
    message(WARNING "WindowLifecycle is unavailable. Supply the Windows x64 SDL3 development package from Engine/Documentation/Build.md. HostTopology is available.")
endif()
