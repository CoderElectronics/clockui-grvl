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
# scripts/patches/grvl-scroll.patch makes a fling in VerticalScrollView depend on time and not on the
# frame rate, so a list does not coast far on a slow device. It is skipped if already applied.
include(FetchContent)
FetchContent_Declare(
  grvl
  GIT_REPOSITORY https://github.com/antmicro/grvl.git
  GIT_TAG 34a0d12f42eca174585b84c87ac4595332d145a3
  PATCH_COMMAND ${CMAKE_COMMAND}
                -DPATCH_FILE=${CMAKE_CURRENT_SOURCE_DIR}/scripts/patches/grvl-scroll.patch
                -P ${CMAKE_CURRENT_SOURCE_DIR}/scripts/patches/apply_patch.cmake)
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

# nlohmann/json, for the config file with the alarms and the settings
FetchContent_Declare(
  json
  GIT_REPOSITORY https://github.com/nlohmann/json.git
  GIT_TAG v3.11.3
  GIT_SHALLOW TRUE)
set(JSON_BuildTests OFF CACHE BOOL "" FORCE)
set(JSON_Install OFF CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(json)

add_executable(clockui
  src/main.cpp
  src/airplay.cpp
  src/config.cpp
  src/network.cpp
  src/platform.cpp
  src/analog_hands.cpp
  src/round_widgets.cpp
  src/snoopy_background.cpp
  src/snoopy_sprite.cpp
  src/sound.cpp)
target_link_libraries(clockui PRIVATE grvl miniaudio nlohmann_json::nlohmann_json)

# The fonts, images and XML are read from the romfs folder next to the executable.
# In the build folder that is a link to romfs/ of the source tree, so edits show up on
# the next start without rebuilding. To deploy, copy the executable and the romfs
# folder (a real one, not the link) to the same place.
add_custom_command(TARGET clockui POST_BUILD
  COMMAND ${CMAKE_COMMAND} -E create_symlink
          ${CMAKE_CURRENT_SOURCE_DIR}/romfs $<TARGET_FILE_DIR:clockui>/romfs
  VERBATIM)
