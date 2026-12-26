#!/bin/sh
# MINIZ is the folder with miniz.c and miniz.h 3.0.2 (github.com/richgel999/miniz/releases); the ESP32 has it built in.
set -e
T="$(cd "$(dirname "$0")" && pwd)"; L="$T/../board/Tinyou"; O="$(mktemp -d)"
gcc -O1 -c "$L/assets.c" -o "$O/a.o"; gcc -O2 -w -c "$MINIZ/miniz.c" -o "$O/m.o"
g++ -std=c++17 -O1 -g -Wall -fsanitize=address,undefined -I"$MINIZ" "$T/test.cpp" "$L"/src/tinypeople/Brain.cpp "$L"/src/tinypeople/Message.cpp "$L"/src/tinypeople/Plan.cpp "$L"/src/tinypeople/Talk.cpp "$L"/src/tinypeople/TouchMap.cpp "$L"/src/tinypeople/Player.cpp "$L"/src/tinypeople/Paper.cpp "$L"/src/tinypeople/Log.cpp "$L"/src/tinypeople/Diary.cpp "$L"/src/tinypeople/Menu.cpp "$O/a.o" "$O/m.o" -o "$O/t"
"$O/t" "$1"
