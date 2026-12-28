#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")"
em++ native/web.cpp native/splash_renderer.cpp -std=c++20 -O3 -DNDEBUG --no-entry \
  -sMODULARIZE=1 -sEXPORT_ES6=1 -sENVIRONMENT=web -sALLOW_MEMORY_GROWTH=1 \
  -sINITIAL_MEMORY=33554432 -sFILESYSTEM=0 -sMIN_WEBGL_VERSION=1 -sMAX_WEBGL_VERSION=1 \
  -sGL_SUPPORT_AUTOMATIC_ENABLE_EXTENSIONS=0 -sEXPORTED_RUNTIME_METHODS=HEAP16 -o engine.mjs
