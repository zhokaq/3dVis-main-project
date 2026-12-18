cmake_minimum_required(VERSION 3.16)

project(3dVis VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
set(CMAKE_AUTOUIC ON)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

# ---------------------------------------------------------------------------
# Scene data and math (no Qt dependency)
# ---------------------------------------------------------------------------
add_library(vis_core STATIC
    src/core/default_scene.cpp
    src/core/default_scene.hpp
    src/core/scene.hpp
    src/core/material.hpp
    src/core/vec3.hpp
)
target_include_directories(vis_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src/core)

if(MSVC)
    target_compile_options(vis_core PRIVATE /O2 /W3 /utf-8)
else()
    target_compile_options(vis_core PRIVATE -O3 -Wall -Wextra)
endif()

# ---------------------------------------------------------------------------
# Qt 6 GUI
# ---------------------------------------------------------------------------
option(BUILD_GUI "Build the Qt 6 Widgets GUI application" ON)
if(BUILD_GUI)
    find_package(Qt6 6.2 REQUIRED COMPONENTS Widgets OpenGLWidgets)

    # qt_add_executable handles the WinMain entry point automatically on Windows
    # (when building with MSVC and a WIN32 GUI subsystem) and behaves like
    # add_executable on Linux.
    qt_add_executable(3dVis
        src/app/main.cpp
        src/app/mainwindow.cpp
        src/app/mainwindow.hpp
        src/app/gpuview.cpp
        src/app/gpuview.hpp
        src/app/doubleslider.cpp
        src/app/doubleslider.hpp
        src/app/shaders.qrc
    )
    target_link_libraries(3dVis PRIVATE vis_core Qt6::Widgets Qt6::OpenGLWidgets)
    set_target_properties(3dVis PROPERTIES OUTPUT_NAME "3dVis-main-project")

    if(MSVC)
        target_compile_options(3dVis PRIVATE /O2 /UTF-8)
    else()
        target_compile_options(3dVis PRIVATE -O3 -Wall -Wextra)
    endif()
endif()
