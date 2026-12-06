cmake_minimum_required(VERSION 3.16)
project(path-tracing LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Default to an optimised build when a type is not supplied (e.g. plain `cmake -B build`).
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

# Match the original makefile's optimisation level for release builds.
set(CMAKE_CXX_FLAGS_RELEASE "-O2 -DNDEBUG")

find_package(Threads REQUIRED)

# Core renderer logic, built as a static library so tests can link against it.
add_library(pathtracer_core STATIC
  src/camera.cpp
  src/color.cpp
  src/image.cpp
  src/light.cpp
  src/material.cpp
  src/objects.cpp
  src/random.cpp
  src/renderer.cpp
  src/sample.cpp
  src/scene.cpp
)
target_include_directories(pathtracer_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(pathtracer_core PUBLIC Threads::Threads)

# The renderer executable.
add_executable(path-tracer src/main.cpp)
target_link_libraries(path-tracer PRIVATE pathtracer_core)
