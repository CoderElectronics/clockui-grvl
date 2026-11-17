cmake_minimum_required(VERSION 3.20)
project(clockui LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

# grvl includes <SDL2/SDL.h>, which a prefix install (Homebrew, apt) provides but an
# SDL2.framework does not. Look for frameworks last so that a stray one in
# /Library/Frameworks does not win.
set(CMAKE_FIND_FRAMEWORK LAST)
find_package(SDL2 REQUIRED)

# grvl links a plain "SDL2" and expects that to bring the include paths along, which
# only the imported SDL2::SDL2 target does.
add_library(SDL2 INTERFACE)
target_link_libraries(SDL2 INTERFACE SDL2::SDL2)

# grvl, with its SDL2 backend. The commit is pinned: the widgets in src/ use
# Painter::DrawAntialiasedPixel, which later grvl versions moved elsewhere.
include(FetchContent)
FetchContent_Declare(
  grvl
  GIT_REPOSITORY https://github.com/antmicro/grvl.git
  GIT_TAG 34a0d12f42eca174585b84c87ac4595332d145a3)
set(GRVL_LINUX_DESKTOP ON CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(grvl)

# miniaudio, which builds as a library of its own with the audio backends of the platform.
# The decoders and nodes it offers on top are not needed.
FetchContent_Declare(
  miniaudio
  GIT_REPOSITORY https://github.com/mackron/miniaudio.git
  GIT_TAG 0.11.26
  GIT_SHALLOW TRUE)
set(MINIAUDIO_NO_EXTRA_NODES ON CACHE BOOL "" FORCE)
set(MINIAUDIO_NO_LIBVORBIS ON CACHE BOOL "" FORCE)
set(MINIAUDIO_NO_LIBOPUS ON CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(miniaudio)

add_executable(clockui
  src/main.cpp
  src/analog_hands.cpp
  src/round_widgets.cpp
  src/sound.cpp)
target_link_libraries(clockui PRIVATE grvl miniaudio)

# Where the fonts, images and XML are read from at run time. This is the source
# tree, so edits to romfs/ show up on the next start without rebuilding. Run
# `clockui <dir>` to use another copy.
target_compile_definitions(clockui PRIVATE
  ROMFS_PATH="${CMAKE_CURRENT_SOURCE_DIR}/romfs")
