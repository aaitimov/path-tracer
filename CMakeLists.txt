cmake_minimum_required(VERSION 3.24)
project(path-tracer LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Always write compile_commands.json to the build directory: editors (VS Code, clangd) need it to
# find the headers of the fetched dependencies. Ignored by the Visual Studio and Xcode generators.
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# Default to an optimised build when a type is not supplied (e.g. plain `cmake -B build`).
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

find_package(Threads REQUIRED)

option(PT_BUILD_TESTS "Build the unit tests" ON)
option(PT_CLANG_TIDY "Run clang-tidy on the project sources while building" OFF)
option(PT_LTO "Link-time optimisation for Release builds (about 5% faster)" ON)
option(PT_BUILD_VIEWER "Build the realtime viewer (fetches and builds SDL3)" ON)

# Release uses CMake's default -O3 -DNDEBUG. LTO lets the compiler inline across translation units.
if(PT_LTO)
  include(CheckIPOSupported)
  check_ipo_supported(RESULT PT_IPO_SUPPORTED OUTPUT PT_IPO_MESSAGE LANGUAGES CXX)
  if(PT_IPO_SUPPORTED)
    set(CMAKE_INTERPROCEDURAL_OPTIMIZATION_RELEASE ON)
  else()
    message(STATUS "LTO is not supported by this toolchain: ${PT_IPO_MESSAGE}")
  endif()
endif()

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

FetchContent_Declare(CLI11
  GIT_REPOSITORY https://github.com/CLIUtils/CLI11.git
  GIT_TAG v2.4.2
  GIT_SHALLOW TRUE
  FIND_PACKAGE_ARGS NAMES CLI11
)
set(CLI11_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(CLI11_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(CLI11_INSTALL OFF CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(CLI11)

FetchContent_Declare(nlohmann_json
  GIT_REPOSITORY https://github.com/nlohmann/json.git
  GIT_TAG v3.11.3
  GIT_SHALLOW TRUE
  FIND_PACKAGE_ARGS NAMES nlohmann_json
)
set(JSON_BuildTests OFF CACHE INTERNAL "")
set(JSON_Install OFF CACHE INTERNAL "")
FetchContent_MakeAvailable(nlohmann_json)

# Core renderer logic, built as a static library (the executable links it now;
# tests will link it once they are added).
add_library(pathtracer_core STATIC
  src/brdf.cpp
  src/bvh.cpp
  src/camera.cpp
  src/cli.cpp
  src/color.cpp
  src/image.cpp
  src/light.cpp
  src/material.cpp
  src/obj.cpp
  src/objects.cpp
  src/random.cpp
  src/orbit_camera.cpp
  src/renderer.cpp
  src/sample.cpp
  src/scene.cpp
  src/scene_file.cpp
  src/view_controller.cpp
)
target_include_directories(pathtracer_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(pathtracer_core PUBLIC Threads::Threads glm::glm CLI11::CLI11 nlohmann_json::nlohmann_json)

# TRIAL: build the diffuse and glossy BRDFs from shaders/brdf.slang instead of the C++ in
# src/brdf.cpp. The Slang compiler is taken from SLANG_DIR, or downloaded (pinned release).
option(PT_SLANG_BRDF "Trial: BRDFs generated from Slang" OFF)
if(PT_SLANG_BRDF)
  if(NOT SLANG_DIR)
    set(PT_SLANG_VERSION 2026.23.1)
    if(CMAKE_HOST_SYSTEM_NAME STREQUAL "Darwin" AND CMAKE_HOST_SYSTEM_PROCESSOR STREQUAL "arm64")
      set(PT_SLANG_PLATFORM macos-aarch64)
    elseif(CMAKE_HOST_SYSTEM_NAME STREQUAL "Linux" AND CMAKE_HOST_SYSTEM_PROCESSOR STREQUAL "x86_64")
      set(PT_SLANG_PLATFORM linux-x86_64)
    elseif(CMAKE_HOST_SYSTEM_NAME STREQUAL "Windows")
      set(PT_SLANG_PLATFORM windows-x86_64)
    else()
      message(FATAL_ERROR "No pinned Slang release for this platform; set SLANG_DIR")
    endif()
    FetchContent_Declare(slang
      URL https://github.com/shader-slang/slang/releases/download/v${PT_SLANG_VERSION}/slang-${PT_SLANG_VERSION}-${PT_SLANG_PLATFORM}.tar.gz
      DOWNLOAD_EXTRACT_TIMESTAMP TRUE
    )
    FetchContent_MakeAvailable(slang)
    set(SLANG_DIR ${slang_SOURCE_DIR})
  endif()
  find_program(SLANGC_EXE slangc PATHS ${SLANG_DIR}/bin NO_DEFAULT_PATH REQUIRED)

  set(PT_SLANG_GENERATED ${CMAKE_CURRENT_BINARY_DIR}/generated/brdf_slang.inc)
  add_custom_command(
    OUTPUT ${PT_SLANG_GENERATED}
    COMMAND ${CMAKE_COMMAND} -E make_directory ${CMAKE_CURRENT_BINARY_DIR}/generated
    COMMAND ${SLANGC_EXE} ${CMAKE_CURRENT_SOURCE_DIR}/shaders/brdf.slang -target cpp -o ${PT_SLANG_GENERATED}
    DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/shaders/brdf.slang
    VERBATIM
  )
  add_custom_target(pt_slang DEPENDS ${PT_SLANG_GENERATED})
  add_dependencies(pathtracer_core pt_slang)
  target_include_directories(pathtracer_core PRIVATE ${CMAKE_CURRENT_BINARY_DIR}/generated ${SLANG_DIR}/include)
  target_compile_definitions(pathtracer_core PRIVATE PT_SLANG_BRDF)
  set_source_files_properties(src/brdf.cpp PROPERTIES OBJECT_DEPENDS ${PT_SLANG_GENERATED})
endif()

# The renderer executable. Programs live in apps/, one folder each; the library is in src/.
add_executable(path-tracer apps/path-tracer/main.cpp)
target_link_libraries(path-tracer PRIVATE pathtracer_core)

# The realtime viewer: a window on top of the core library. On by default; -DPT_BUILD_VIEWER=OFF
# skips it, and with it the SDL3 download and the need for a windowing system. SDL3 is used from
# the system if CMake finds it, and otherwise built from a pinned release, as a static library.
if(PT_BUILD_VIEWER)
  FetchContent_Declare(SDL3
    GIT_REPOSITORY https://github.com/libsdl-org/SDL.git
    GIT_TAG release-3.4.22
    GIT_SHALLOW TRUE
    FIND_PACKAGE_ARGS 3 NAMES SDL3
  )
  set(SDL_SHARED OFF CACHE BOOL "" FORCE)
  set(SDL_STATIC ON CACHE BOOL "" FORCE)
  set(SDL_TESTS OFF CACHE BOOL "" FORCE)
  set(SDL_EXAMPLES OFF CACHE BOOL "" FORCE)
  set(SDL_INSTALL OFF CACHE BOOL "" FORCE)
  FetchContent_MakeAvailable(SDL3)

  add_executable(path-tracer-viewer apps/path-tracer-viewer/main.cpp)
  target_link_libraries(path-tracer-viewer PRIVATE pathtracer_core SDL3::SDL3)
endif()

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
  set_target_properties(pathtracer_core path-tracer PROPERTIES CXX_CLANG_TIDY "${CLANG_TIDY_EXE};--header-filter=^${CMAKE_SOURCE_DIR}/src/")
endif()
