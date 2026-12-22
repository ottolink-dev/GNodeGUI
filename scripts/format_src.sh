#!/bin/bash
set -euo pipefail

DIRS=("GNodeGUI/include" "GNodeGUI/src" "tests")
FORMAT_CMD=(clang-format -style=file:scripts/clang_style -i)

for dir in "${DIRS[@]}"; do
  while IFS= read -r -d '' file; do
    echo "${file}"
    "${FORMAT_CMD[@]}" "${file}"
  done < <(find "${dir}" -type f \( -iname '*.hpp' -o -iname '*.cpp' \) -print0)
done

cmake-format -i CMakeLists.txt GNodeGUI/CMakeLists.txt tests/CMakeLists.txt tests/*/CMakeLists.txt
