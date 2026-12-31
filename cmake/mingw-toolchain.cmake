# MinGW-w64 / zig cross-compile toolchain for AURVWave (Windows x86_64).
#
# Usage (MinGW-w64 installed):
#   cmake -S . -B build -DCMAKE_TOOLCHAIN_FILE=cmake/mingw-toolchain.cmake
#   cmake --build build
#
# Usage (zig as the cross compiler, no MinGW install needed):
#   cmake -S . -B build -DCMAKE_TOOLCHAIN_FILE=cmake/mingw-toolchain.cmake \
#         -DZIG_EXECUTABLE=/path/to/zig
#   cmake --build build
# (or set the ZIG environment variable to the zig binary before configuring)
#
# Note: ./build.sh is the primary, tested packaging path (it also builds the
# installer and portable zip); this toolchain covers the app exe via CMake.

set(CMAKE_SYSTEM_NAME Windows)
set(CMAKE_SYSTEM_PROCESSOR x86_64)

# --- Option A: zig -----------------------------------------------------------
if(NOT ZIG_EXECUTABLE AND DEFINED ENV{ZIG})
  set(ZIG_EXECUTABLE "$ENV{ZIG}")
endif()
find_program(ZIG_EXECUTABLE NAMES zig
             HINTS "$ENV{HOME}/workspace/tools/zig/zig-linux-x86_64-0.13.0")

if(ZIG_EXECUTABLE)
  # CMake needs single-executable compilers, so generate tiny wrapper scripts
  # in the build directory that forward to `zig cc/c++/rc`.
  set(_wrap_dir "${CMAKE_BINARY_DIR}/zig-wrappers")
  file(MAKE_DIRECTORY "${_wrap_dir}")
  foreach(_tool cc cxx rc)
    if(_tool STREQUAL "cc")
      set(_zig_cmd "cc -target x86_64-windows-gnu")
    elseif(_tool STREQUAL "cxx")
      set(_zig_cmd "c++ -target x86_64-windows-gnu")
    else()
      set(_zig_cmd "rc")
    endif()
    file(WRITE "${_wrap_dir}/zig-${_tool}"
         "#!/bin/sh\nexec \"${ZIG_EXECUTABLE}\" ${_zig_cmd} \"$@\"\n")
    file(CHMOD "${_wrap_dir}/zig-${_tool}"
         PERMISSIONS OWNER_READ OWNER_WRITE OWNER_EXECUTE
                     GROUP_READ GROUP_EXECUTE WORLD_READ WORLD_EXECUTE)
  endforeach()
  set(CMAKE_C_COMPILER   "${_wrap_dir}/zig-cc")
  set(CMAKE_CXX_COMPILER "${_wrap_dir}/zig-cxx")
  set(CMAKE_RC_COMPILER  "${_wrap_dir}/zig-rc")
  message(STATUS "AURVWave toolchain: zig (${ZIG_EXECUTABLE}) -> x86_64-windows-gnu")
else()
  # --- Option B: MinGW-w64 ---------------------------------------------------
  set(MINGW_PREFIX "x86_64-w64-mingw32" CACHE STRING "MinGW-w64 target prefix")
  find_program(CMAKE_C_COMPILER   NAMES ${MINGW_PREFIX}-gcc)
  find_program(CMAKE_CXX_COMPILER NAMES ${MINGW_PREFIX}-g++)
  find_program(CMAKE_RC_COMPILER  NAMES ${MINGW_PREFIX}-windres)
  if(NOT CMAKE_CXX_COMPILER)
    message(FATAL_ERROR
      "No Windows cross compiler found.\n"
      "Install MinGW-w64 (${MINGW_PREFIX}-g++) or pass "
      "-DZIG_EXECUTABLE=/path/to/zig (zig 0.13 known good), "
      "or simply run ./build.sh.")
  endif()
  message(STATUS "AURVWave toolchain: MinGW-w64 (${CMAKE_CXX_COMPILER})")
endif()

# Only search the target sysroot for libraries/headers, never host programs.
set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_PACKAGE ONLY)
