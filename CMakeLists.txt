# AURVSTUDIO 3.0 — native C++17 Win32 DAW.
#
# Cross-build from Linux (either compiler works):
#   cmake -S . -B build -DCMAKE_TOOLCHAIN_FILE=cmake/mingw-toolchain.cmake
#   cmake --build build
#   (cd build && cpack -G ZIP)          # optional portable zip via CPack
#
# ./build.sh is the full packaging path: app exe + GUI installer + portable zip +
# source zip + SHA-256 sums. This file builds the app exe (and install/CPack rules).

cmake_minimum_required(VERSION 3.20)
project(AURVSTUDIO VERSION 3.0.0 LANGUAGES CXX)

if(NOT WIN32 AND NOT CMAKE_CROSSCOMPILING)
  message(WARNING
    "AURVSTUDIO is a Windows (Win32) application. On Linux configure with "
    "-DCMAKE_TOOLCHAIN_FILE=cmake/mingw-toolchain.cmake (MinGW-w64 or zig).")
endif()

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "" FORCE)
endif()

set(AURV_SOURCES
  src/app/main.cpp
  src/ui/ui.cpp
  src/audio/engine.cpp
  src/dsp/effects.cpp
  src/io/io.cpp
  src/ai/ai.cpp
)

# --------------------------------------------------------------------- JUCE -
# HONEST LIMIT: AURVSTUDIO 3.0 is JUCE-ready, not JUCE-based (yet) —
# no JUCE code runs in the shipped build, so there is no VST3 hosting,
# ASIO, or JUCE MP3/OGG codec support until the migration in docs/JUCE.md
# is done on a JUCE-supported (MSVC) toolchain. The default build below is the default build is the
# native Win32 engine and needs no JUCE install. JUCE is not installed in
# this build environment and cross-compiling JUCE for Windows with zig/MinGW
# is not a supported upstream configuration, so -DAURV_USE_JUCE=ON is meant
# for a Windows/MSVC (or macOS/Linux native) build with JUCE available.
# See docs/JUCE.md for the module mapping and migration path.
option(AURV_USE_JUCE "Link JUCE modules (requires a JUCE install; see docs/JUCE.md)" OFF)
option(AURV_FETCH_JUCE "Fetch JUCE via FetchContent if not found (needs internet)" OFF)
if(AURV_USE_JUCE)
  find_package(JUCE CONFIG QUIET)
  if(NOT JUCE_FOUND AND AURV_FETCH_JUCE)
    include(FetchContent)
    FetchContent_Declare(JUCE
      GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
      GIT_TAG 7.0.12)  # placeholder pin; bump deliberately, check licence
    FetchContent_MakeAvailable(JUCE)
  endif()
  if(NOT TARGET juce::juce_audio_basics)
    message(FATAL_ERROR
      "AURV_USE_JUCE=ON but JUCE was not found.\n"
      "JUCE is not installed here and cannot be cross-compiled for Windows "
      "with zig in this build. Either:\n"
      "  * build the default native Win32 engine (AURV_USE_JUCE=OFF), or\n"
      "  * install JUCE and pass -DCMAKE_PREFIX_PATH=<juce-install> on a "
      "Windows/MSVC build, or\n"
      "  * pass -DAURV_FETCH_JUCE=ON to download JUCE (needs internet; "
      "still needs a JUCE-supported compiler, not zig cross).\n"
      "See docs/JUCE.md.")
  endif()
  message(STATUS "AURVSTUDIO: JUCE found, linking modules (migration scaffold)")
endif()

# Fail early and clearly if the v3 sources have not landed yet.
# NOTE: source file list is unchanged from v2 (same .cpp files).
set(_missing "")
foreach(_src IN LISTS AURV_SOURCES)
  if(NOT EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/${_src}")
    list(APPEND _missing "  ${_src}")
  endif()
endforeach()
if(_missing)
  string(REPLACE ";" "\n" _missing_text "${_missing}")
  message(FATAL_ERROR
    "AURVSTUDIO sources are missing:\n${_missing_text}\n"
    "The v3 sources must exist before configuring (see README.md).")
endif()

# Version info + icon, when present.
set(AURV_RESOURCES "")
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/resources/aurv.rc")
  list(APPEND AURV_RESOURCES resources/aurv.rc)
  # Let the resource compiler find aurv.ico next to the .rc file.
  set_source_files_properties(resources/aurv.rc PROPERTIES
    COMPILE_OPTIONS "-I${CMAKE_CURRENT_SOURCE_DIR}/resources")
endif()

add_executable(AURVSTUDIO WIN32 ${AURV_SOURCES} ${AURV_RESOURCES})

target_include_directories(AURVSTUDIO PRIVATE
  src src/core src/audio src/dsp src/io src/ui src/ai)

target_compile_options(AURVSTUDIO PRIVATE
  $<$<CXX_COMPILER_ID:GNU,Clang>:-O2 -Wall -Wextra -Wno-unused-parameter>)

# Static runtime so the exe runs on a clean Windows install with no DLLs.
target_link_options(AURVSTUDIO PRIVATE
  $<$<CXX_COMPILER_ID:GNU,Clang>:-static -static-libgcc -static-libstdc++>)

target_link_libraries(AURVSTUDIO PRIVATE
  winmm gdi32 user32 kernel32 comdlg32 shell32 ole32 uuid)

if(AURV_USE_JUCE)
  # Migration scaffold: modules are linked and AURV_USE_JUCE=1 is defined so
  # sources can adopt JUCE incrementally (docs/JUCE.md). The current Win32
  # sources do not call JUCE yet, so this changes no behaviour by itself.
  target_compile_definitions(AURVSTUDIO PRIVATE
    AURV_USE_JUCE=1 JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
  target_link_libraries(AURVSTUDIO PRIVATE
    juce::juce_audio_basics
    juce::juce_audio_devices
    juce::juce_audio_formats
    juce::juce_audio_processors
    juce::juce_audio_utils
    juce::juce_dsp
    juce::juce_gui_basics
    juce::juce_gui_extra)
  if(COMMAND juce_generate_juce_header)
    juce_generate_juce_header(AURVSTUDIO)
  endif()
endif()

set_target_properties(AURVSTUDIO PROPERTIES
  OUTPUT_NAME "AURVSTUDIO"
  RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/dist")

# ------------------------------------------------------------------ install -
include(GNUInstallDirs)
install(TARGETS AURVSTUDIO RUNTIME DESTINATION .)
install(FILES README.md LICENSE DESTINATION . OPTIONAL)
install(FILES docs/USER_GUIDE.md docs/JUCE.md docs/LOGO.md DESTINATION docs OPTIONAL)
install(FILES resources/aurvstudio-logo-black.png
              resources/aurvstudio-logo-black-256.png
              resources/aurvstudio-logo-black.svg
        DESTINATION resources OPTIONAL)
install(DIRECTORY examples/ DESTINATION examples OPTIONAL)

# -------------------------------------------------------------------- CPack -
set(CPACK_GENERATOR "ZIP")
set(CPACK_PACKAGE_NAME "AURVSTUDIO")
set(CPACK_PACKAGE_VENDOR "Rudra")
set(CPACK_PACKAGE_VERSION "${PROJECT_VERSION}")
set(CPACK_PACKAGE_FILE_NAME "AURVSTUDIO-${PROJECT_VERSION}-Portable")
set(CPACK_PACKAGE_DESCRIPTION_SUMMARY
    "AURVSTUDIO 3.0 - native Windows DAW (portable, no installer)")
include(CPack)
