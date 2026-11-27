#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")"
binary=nt1-gui
sources=(*.cpp ../lib/jsoncpp/jsoncpp.cpp)
if [[ -x "$binary" ]]; then
  rebuild=false
  for file in "${sources[@]}" *.hpp ../lib/jsoncpp/json/*.h build.sh; do
    if [[ "$file" -nt "$binary" ]]; then
      rebuild=true
      break
    fi
  done
  if [[ "$rebuild" == false ]]; then exit 0; fi
fi
"${CXX:-c++}" -std=c++17 -O2 -Wall -Wextra -pthread -I../lib/jsoncpp "${sources[@]}" -o "$binary"
