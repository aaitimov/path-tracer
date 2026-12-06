cmake_minimum_required(VERSION 3.24)
project(path-tracing LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Default to an optimised build when a type is not supplied (e.g. plain `cmake -B build`).
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

find_package(Threads REQUIRED)

option(PT_BUILD_TESTS "Build the unit tests" ON)

# Dependencies: use a system/package-manager install if one is found
# (find_package), otherwise fetch a pinned release.
include(FetchContent)
FetchContent_Declare(glm
  GIT_REPOSITORY https://github.com/g-truc/glm.git
  GIT_TAG 1.0.1
  GIT_SHALLOW TRUE
  FIND_PACKAGE_ARGS NAMES glm
)
FetchContent_MakeAvailable(glm)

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
target_link_libraries(pathtracer_core PUBLIC Threads::Threads glm::glm)
# Match the old makefile's -O2 for Release. CMake's default Release flags
# (-O3 -DNDEBUG) are left in place, so user-supplied flags still apply.
target_compile_options(pathtracer_core PUBLIC "$<$<CONFIG:Release>:-O2>")

# The renderer executable.
add_executable(path-tracer src/main.cpp)
target_link_libraries(path-tracer PRIVATE pathtracer_core)

if(PT_BUILD_TESTS)
  FetchContent_Declare(doctest
    GIT_REPOSITORY https://github.com/doctest/doctest.git
    GIT_TAG v2.4.11
    GIT_SHALLOW TRUE
    FIND_PACKAGE_ARGS NAMES doctest
  )
  FetchContent_MakeAvailable(doctest)
  list(APPEND CMAKE_MODULE_PATH ${doctest_SOURCE_DIR}/scripts/cmake)

  enable_testing()
  add_subdirectory(tests)
endif()
