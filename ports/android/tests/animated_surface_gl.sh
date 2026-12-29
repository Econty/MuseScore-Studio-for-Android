#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-only
# Requires a C++20 compiler and EGL/GLES2 development headers/libraries.
set -euo pipefail
cd "$(dirname "$0")/../../.."
build="$(mktemp -d)"
trap 'rm -rf "$build"' EXIT
cxx="${CXX:-g++}"
# Explicit flags can be supplied for a sandbox with versioned Mesa libraries.
read -r -a extra_flags <<< "${GLES_CFLAGS:-}"
read -r -a libs <<< "${GLES_LIBS:--lEGL -lGLESv2}"
mkdir -p "$build/include/android"
cat > "$build/include/android/log.h" <<'HEADER'
#pragma once
#define ANDROID_LOG_ERROR 6
extern "C" int __android_log_print(int,const char*,const char*,...);
HEADER
sources=(
  ports/android/tests/animated_surface_gl.cpp
  ports/android/app/gles_painter.cpp
  ports/android/app/interface_preferences.cpp
  src/framework/global/types/{color,string,bytearray}.cpp
  src/framework/draw/types/{transform,painterpath,bezier}.cpp
  src/framework/global/thirdparty/kors_modularity/modularity/ioc.cpp
  src/framework/global/thirdparty/kors_logger/src/{logger,logdefdest}.cpp
)
objects=()
for i in "${!sources[@]}"; do
  obj="$build/$i.o"
  "$cxx" -std=c++20 -O1 -ffunction-sections -fdata-sections -include memory \
    -DNO_QT_SUPPORT -DMUSE_MODULE_DRAW_USE_FT_BITMAP \
    -I"$build/include" -Isrc/framework -Isrc/framework/draw -Isrc/framework/global -Isrc \
    "${extra_flags[@]}" -c "${sources[$i]}" -o "$obj"
  objects+=("$obj")
done
"$cxx" -Wl,--gc-sections "${objects[@]}" "${libs[@]}" -o "$build/test"
EGL_PLATFORM=surfaceless MESA_SHADER_CACHE_DISABLE=true "$build/test"
EGL_PLATFORM=surfaceless MESA_SHADER_CACHE_DISABLE=true MUSE_TEST_MSAA=4 "$build/test"
