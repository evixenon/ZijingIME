#!/usr/bin/env bash
set -eu
cd -- "$(dirname -- "$0")"
mkdir -p build
"${CXX:-x86_64-w64-mingw32-g++}" -std=c++17 -O2 -Wall -Wextra -Wpedantic -shared -static \
    ime.cpp code_table.cpp -o build/FlyCodeEditableAuto.dll -lole32 -luuid -lgdi32 -ladvapi32
