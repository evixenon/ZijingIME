#!/usr/bin/env bash
set -eu
cd -- "$(dirname -- "$0")"
output=${1:-build}
mkdir -p -- "$output"
"${CXX:-x86_64-w64-mingw32-g++}" -std=c++17 -O2 -Wall -Wextra -Wpedantic -shared -static \
    -I../src/core ime.cpp candidate_window.cpp ../src/core/code_table.cpp ../src/core/input_state.cpp \
    -o "$output/ZijingIME.dll" -lole32 -loleaut32 -luuid -lgdi32 -ladvapi32

"${WINDRES:-x86_64-w64-mingw32-windres}" --preprocessor="${CXX:-x86_64-w64-mingw32-g++}" --preprocessor-arg=-E --preprocessor-arg=-xc --preprocessor-arg=-DRC_INVOKED -O coff editor.rc "$output/editor-resource.o"
"${CXX:-x86_64-w64-mingw32-g++}" -std=c++17 -O2 -Wall -Wextra -Wpedantic -static -D_WIN32_WINNT=0x0A000002 -municode -mwindows \
    -I../src/core -I../src/editor editor.cpp table_file.cpp ../src/editor/table_draft.cpp ../src/core/code_table.cpp \
    "$output/editor-resource.o" -o "$output/ZijingTableEditor.exe" -lgdi32 -ladvapi32 -lcomctl32
