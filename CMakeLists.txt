cmake_minimum_required(VERSION 3.16)
project(path-tracing LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Default to an optimised build when a type is not supplied (e.g. plain `cmake -B build`).
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

find_package(Threads REQUIRED)

# Core renderer logic, built as a static library (the executable links it now;
# tests will link it once they are added).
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
# Match the old makefile's -O2 for Release. CMake's default Release flags
# (-O3 -DNDEBUG) are left in place, so user-supplied flags still apply.
target_compile_options(pathtracer_core PUBLIC "$<$<CONFIG:Release>:-O2>")

# The renderer executable.
add_executable(path-tracer src/main.cpp)
target_link_libraries(path-tracer PRIVATE pathtracer_core)
