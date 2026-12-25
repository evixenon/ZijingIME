#!/usr/bin/env bash
set -euo pipefail
cd -- "$(dirname -- "$0")/.."
if (($# == 0)); then set -- stage1 stage2 stage4; fi
temp=$(mktemp -d)
trap 'rm -rf -- "$temp"' EXIT
for test in "$@"; do
    sources=(src/core/code_table.cpp src/core/input_state.cpp)
    if [[ $test == stage2 ]]; then
        sources+=(src/editor/table_draft.cpp)
    fi
    "${HOST_CXX:-g++}" -std=c++17 -Wall -Wextra -Wpedantic -Isrc/core -Isrc/editor \
        "tests/$test.cpp" "${sources[@]}" -o "$temp/$test"
    "$temp/$test" "$temp/$test.tsv"
done
