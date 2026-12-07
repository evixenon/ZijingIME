#!/usr/bin/env bash
set -eu
cd -- "$(dirname -- "$0")"
mkdir -p build
"${CXX:-x86_64-w64-mingw32-g++}" -std=c++17 -O2 -Wall -Wextra -Wpedantic -shared -static \
    -I../src/core ime.cpp candidate_window.cpp ../src/core/code_table.cpp ../src/core/input_state.cpp \
    -o build/ZijingIME.dll -lole32 -loleaut32 -luuid -lgdi32 -ladvapi32
