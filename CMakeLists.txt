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
option(PT_DENOISE "Denoise with Intel Open Image Denoise (downloads a prebuilt release, about 50 MB)" ON)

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

# Core renderer logic, built as a static library (the executable links it now;
# tests will link it once they are added).
add_library(pathtracer_core STATIC
  src/bvh.cpp
  src/camera.cpp
  src/cli.cpp
  src/gltf.cpp
  src/gltf_extras.cpp
  src/image.cpp
  src/light.cpp
  src/material.cpp
  src/objects.cpp
  src/orbit_camera.cpp
  src/renderer.cpp
  src/sample.cpp
  src/scene.cpp
  src/environment.cpp
  src/scene_file.cpp
  src/shaders.cpp
  src/texture.cpp
  src/view_controller.cpp
)
target_include_directories(pathtracer_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(pathtracer_core PUBLIC Threads::Threads glm::glm CLI11::CLI11)

# stb_image reads image files for textures: one header (public domain), pinned to a commit.
FetchContent_Declare(stb_image
  URL https://raw.githubusercontent.com/nothings/stb/6b5799bae8a1fe3792691ef4b72ae26434c3e799/stb_image.h
  URL_HASH SHA256=dfc2aadda6295f67f677587773f25e5bf8c8ad427ed0db7c518525c91e72e020
  DOWNLOAD_NO_EXTRACT TRUE
)
# stb_image_write writes PNG files, from the same commit.
FetchContent_Declare(stb_image_write
  URL https://raw.githubusercontent.com/nothings/stb/6b5799bae8a1fe3792691ef4b72ae26434c3e799/stb_image_write.h
  URL_HASH SHA256=5d89edc8bffd848f3e138b2a1dbec67aadbed591894bde16ade7c83dc233af9b
  DOWNLOAD_NO_EXTRACT TRUE
)
FetchContent_MakeAvailable(stb_image stb_image_write)
# Their implementations in their own library, without clang-tidy: it is not our code.
add_library(pt_stb_image STATIC src/stb_image.cpp src/stb_image_write.cpp)
target_include_directories(pt_stb_image SYSTEM PUBLIC ${stb_image_SOURCE_DIR}
  ${stb_image_write_SOURCE_DIR})
set_target_properties(pt_stb_image PROPERTIES CXX_CLANG_TIDY "")
target_link_libraries(pathtracer_core PRIVATE pt_stb_image)

# cgltf reads glTF scenes: one header (MIT), pinned to a release.
FetchContent_Declare(cgltf
  URL https://raw.githubusercontent.com/jkuhlmann/cgltf/v1.15/cgltf.h
  URL_HASH SHA256=e378a21c084bf1f288bb799de827bb26906efb024255f1ecf1705ea13f11c6ec
  DOWNLOAD_NO_EXTRACT TRUE
)
FetchContent_MakeAvailable(cgltf)
add_library(pt_cgltf STATIC src/cgltf.cpp)
target_include_directories(pt_cgltf SYSTEM PUBLIC ${cgltf_SOURCE_DIR})
set_target_properties(pt_cgltf PROPERTIES CXX_CLANG_TIDY "")
target_link_libraries(pathtracer_core PRIVATE pt_cgltf)

# The rendering code is written in Slang (shaders/), so that CPU and GPU can share it. The Slang
# compiler turns it into C++ at build time. It is taken from SLANG_DIR if given, and otherwise a pinned
# release is downloaded.
if(NOT SLANG_DIR)
  set(PT_SLANG_VERSION 2026.23.1)
  if(CMAKE_HOST_SYSTEM_PROCESSOR MATCHES "^(arm64|aarch64|ARM64)$")
    set(PT_SLANG_ARCH aarch64)
  elseif(CMAKE_HOST_SYSTEM_PROCESSOR MATCHES "^(x86_64|AMD64)$")
    set(PT_SLANG_ARCH x86_64)
  else()
    message(FATAL_ERROR "No pinned Slang release for ${CMAKE_HOST_SYSTEM_PROCESSOR}; set SLANG_DIR")
  endif()
  if(CMAKE_HOST_SYSTEM_NAME STREQUAL "Darwin")
    set(PT_SLANG_PLATFORM macos-${PT_SLANG_ARCH})
  elseif(CMAKE_HOST_SYSTEM_NAME STREQUAL "Linux")
    set(PT_SLANG_PLATFORM linux-${PT_SLANG_ARCH})
  elseif(CMAKE_HOST_SYSTEM_NAME STREQUAL "Windows")
    set(PT_SLANG_PLATFORM windows-${PT_SLANG_ARCH})
  else()
    message(FATAL_ERROR "No pinned Slang release for ${CMAKE_HOST_SYSTEM_NAME}; set SLANG_DIR")
  endif()
  FetchContent_Declare(slang
    URL https://github.com/shader-slang/slang/releases/download/v${PT_SLANG_VERSION}/slang-${PT_SLANG_VERSION}-${PT_SLANG_PLATFORM}.tar.gz
    DOWNLOAD_EXTRACT_TIMESTAMP FALSE
  )
  FetchContent_MakeAvailable(slang)
  set(SLANG_DIR ${slang_SOURCE_DIR})
endif()
find_program(SLANGC_EXE slangc PATHS ${SLANG_DIR}/bin NO_DEFAULT_PATH NO_CACHE REQUIRED)

# A different compiler at the same path must regenerate the code too, which timestamps do not
# guarantee. The stamp holds the compiler's path and version, and is rewritten only when they change.
execute_process(COMMAND ${SLANGC_EXE} -v OUTPUT_VARIABLE PT_SLANGC_OUT ERROR_VARIABLE PT_SLANGC_ERR
  COMMAND_ERROR_IS_FATAL ANY)
set(PT_SLANG_STAMP ${CMAKE_CURRENT_BINARY_DIR}/generated/slangc.stamp)
file(CONFIGURE OUTPUT ${PT_SLANG_STAMP} CONTENT "${SLANGC_EXE}\n${PT_SLANGC_OUT}${PT_SLANGC_ERR}")

# shaders/cpu.slang imports the modules the CPU renderer uses; all of them become one C++ file.
file(GLOB PT_SHADERS CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/shaders/*.slang)
set(PT_SLANG_GENERATED ${CMAKE_CURRENT_BINARY_DIR}/generated/shaders_cpu.inc)
add_custom_command(
  OUTPUT ${PT_SLANG_GENERATED}
  COMMAND ${CMAKE_COMMAND} -E make_directory ${CMAKE_CURRENT_BINARY_DIR}/generated
  COMMAND ${SLANGC_EXE} ${CMAKE_CURRENT_SOURCE_DIR}/shaders/cpu.slang -target cpp -o ${PT_SLANG_GENERATED}
  DEPENDS ${PT_SHADERS} ${PT_SLANG_STAMP}
  VERBATIM
)
add_custom_target(pt_slang DEPENDS ${PT_SLANG_GENERATED})
add_dependencies(pathtracer_core pt_slang)
# SYSTEM: warnings from the compiler's headers and generated code are not ours to fix.
target_include_directories(pathtracer_core SYSTEM PRIVATE ${CMAKE_CURRENT_BINARY_DIR}/generated ${SLANG_DIR}/include)
set_source_files_properties(src/shaders.cpp PROPERTIES OBJECT_DEPENDS ${PT_SLANG_GENERATED})
# The shaders read the scene's C++ arrays in place through their own structs of the same layout.
# That is type punning, which strict aliasing lets the optimiser assume never happens (across files
# too, with LTO). Accesses compiled without it are assumed to alias anything, so this one file is
# enough. MSVC does not use strict aliasing.
if(CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU")
  set_source_files_properties(src/shaders.cpp PROPERTIES COMPILE_OPTIONS -fno-strict-aliasing)
endif()

# The GPU backend: Metal on macOS (src/metal_gpu.mm, Objective-C++), none elsewhere yet. The kernel,
# shaders/gpu.slang, becomes Metal source here, embedded in the library as a string; Metal compiles
# it when the program starts, so the build needs no Metal compiler.
if(APPLE)
  enable_language(OBJCXX)
  set(PT_METAL_SOURCE ${CMAKE_CURRENT_BINARY_DIR}/generated/gpu.metal)
  set(PT_METAL_GENERATED ${CMAKE_CURRENT_BINARY_DIR}/generated/gpu_metal.inc)
  add_custom_command(
    OUTPUT ${PT_METAL_GENERATED}
    COMMAND ${CMAKE_COMMAND} -E make_directory ${CMAKE_CURRENT_BINARY_DIR}/generated
    COMMAND ${SLANGC_EXE} ${CMAKE_CURRENT_SOURCE_DIR}/shaders/gpu.slang -target metal
      -entry renderPass -stage compute -entry renderPassTranslucent -stage compute
      -o ${PT_METAL_SOURCE}
    COMMAND ${CMAKE_COMMAND} -DINPUT=${PT_METAL_SOURCE} -DOUTPUT=${PT_METAL_GENERATED}
      -P ${CMAKE_CURRENT_SOURCE_DIR}/cmake/embed_text.cmake
    DEPENDS ${PT_SHADERS} ${PT_SLANG_STAMP} ${CMAKE_CURRENT_SOURCE_DIR}/cmake/embed_text.cmake
    VERBATIM
  )
  add_custom_target(pt_metal DEPENDS ${PT_METAL_GENERATED})
  add_dependencies(pathtracer_core pt_metal)
  target_sources(pathtracer_core PRIVATE src/metal_gpu.mm)
  set_source_files_properties(src/metal_gpu.mm PROPERTIES
    COMPILE_OPTIONS -fobjc-arc OBJECT_DEPENDS ${PT_METAL_GENERATED})
  target_link_libraries(pathtracer_core PUBLIC "-framework Metal" "-framework Foundation")
else()
  target_sources(pathtracer_core PRIVATE src/gpu_none.cpp)
endif()

# Denoising: Intel Open Image Denoise (OIDN), a pretrained neural network, from OIDN_DIR if given and
# otherwise a pinned prebuilt release. It is a shared library (with its network weights and its CPU
# and GPU backends as further libraries next to it), so the programs find it through their rpath, and
# on Windows its DLLs are copied next to them. -DPT_DENOISE=OFF leaves it out (src/denoiser_none.cpp).
# The prebuilt package is chosen by the machine the programs are built for (CMAKE_SYSTEM_PROCESSOR,
# or CMAKE_OSX_ARCHITECTURES on macOS); where there is none, denoising is left out with a warning.
if(PT_DENOISE AND NOT OIDN_DIR)
  set(PT_OIDN_ARCH ${CMAKE_SYSTEM_PROCESSOR})
  if(APPLE AND CMAKE_OSX_ARCHITECTURES)
    set(PT_OIDN_ARCH ${CMAKE_OSX_ARCHITECTURES})
  endif()
  if(APPLE AND PT_OIDN_ARCH MATCHES "^(arm64|aarch64)$")
    set(PT_OIDN_PACKAGE arm64.macos.tar.gz)
  elseif(APPLE AND PT_OIDN_ARCH STREQUAL "x86_64")
    set(PT_OIDN_PACKAGE x86_64.macos.tar.gz)
  elseif(WIN32 AND PT_OIDN_ARCH MATCHES "^(AMD64|x86_64)$")
    set(PT_OIDN_PACKAGE x64.windows.zip)
  elseif(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND PT_OIDN_ARCH STREQUAL "x86_64")
    set(PT_OIDN_PACKAGE x86_64.linux.tar.gz)
  else()
    message(WARNING "No prebuilt Open Image Denoise for ${CMAKE_SYSTEM_NAME} on ${PT_OIDN_ARCH}: "
      "building without denoising (set OIDN_DIR to an install to have it)")
    set(PT_DENOISE OFF)
  endif()
endif()
if(PT_DENOISE)
  if(NOT OIDN_DIR)
    set(PT_OIDN_VERSION 2.5.1)
    FetchContent_Declare(oidn
      URL https://github.com/RenderKit/oidn/releases/download/v${PT_OIDN_VERSION}/oidn-${PT_OIDN_VERSION}.${PT_OIDN_PACKAGE}
    )
    FetchContent_MakeAvailable(oidn)
    set(OIDN_DIR ${oidn_SOURCE_DIR})
  endif()
  find_package(OpenImageDenoise 2 CONFIG REQUIRED PATHS ${OIDN_DIR} NO_DEFAULT_PATH)
  target_sources(pathtracer_core PRIVATE src/denoiser.cpp)
  target_link_libraries(pathtracer_core PUBLIC OpenImageDenoise)
  file(GLOB PT_OIDN_DLLS ${OIDN_DIR}/bin/*.dll)
else()
  target_sources(pathtracer_core PRIVATE src/denoiser_none.cpp)
endif()

# A Windows program finds DLLs only next to it (or on PATH), and OIDN loads some of its own
# (its CPU backend, TBB) only when it starts: copy all of them next to the program.
function(pt_copy_oidn_dlls target)
  if(PT_OIDN_DLLS)
    add_custom_command(TARGET ${target} POST_BUILD
      COMMAND ${CMAKE_COMMAND} -E copy_if_different ${PT_OIDN_DLLS} $<TARGET_FILE_DIR:${target}>)
  endif()
endfunction()

# The renderer executable. Programs live in apps/, one folder each; the library is in src/.
add_executable(path-tracer apps/path-tracer/main.cpp)
target_link_libraries(path-tracer PRIVATE pathtracer_core)
pt_copy_oidn_dlls(path-tracer)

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
  if(APPLE)
    # The File menu with "Export Image..." (Objective-C++; SDL has no menus).
    target_sources(path-tracer-viewer PRIVATE apps/path-tracer-viewer/export_menu.mm)
    set_source_files_properties(apps/path-tracer-viewer/export_menu.mm PROPERTIES
      COMPILE_OPTIONS -fobjc-arc)
    target_link_libraries(path-tracer-viewer PRIVATE "-framework AppKit")
  endif()
  pt_copy_oidn_dlls(path-tracer-viewer)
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
