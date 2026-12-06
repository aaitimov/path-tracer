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
option(PT_CLANG_TIDY "Run clang-tidy on the project sources while building" OFF)

# Dependencies: glm prefers a system/package-manager install (find_package) and
# falls back to a pinned release; doctest is always fetched.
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
  src/cornell_box.cpp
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
# Zero-initialise glm vectors, as the previous hand-written Vec3 did.
target_compile_definitions(pathtracer_core PUBLIC GLM_FORCE_CTOR_INIT)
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
  )
  # doctest 2.4.11 declares cmake_minimum_required(VERSION 3.0), which CMake 4+ rejects.
  set(CMAKE_POLICY_VERSION_MINIMUM 3.5)
  FetchContent_MakeAvailable(doctest)
  list(APPEND CMAKE_MODULE_PATH ${doctest_SOURCE_DIR}/scripts/cmake)

  enable_testing()
  add_subdirectory(tests)
endif()

if(PT_CLANG_TIDY)
  find_program(CLANG_TIDY_EXE NAMES clang-tidy REQUIRED
    HINTS /opt/homebrew/opt/llvm/bin /usr/local/opt/llvm/bin)
  set_target_properties(pathtracer_core path-tracer PROPERTIES CXX_CLANG_TIDY "${CLANG_TIDY_EXE}")
endif()
