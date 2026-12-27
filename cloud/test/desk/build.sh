#!/bin/sh
# The board's own code for AWS, as a program for this computer.   sh build.sh OUT      Needs g++ and Mbed TLS (libmbedtls-dev).
set -e
D="$(cd "$(dirname "$0")" && pwd)"; L="$D/../../../board/Tinyou/src/tinypeople"
g++ -std=c++17 -O1 -w -I"$D" "$D/desk.cpp" "$L/Away.cpp" "$L/Lock.cpp" "$L/Message.cpp" "$L/Diary.cpp" -lmbedtls -lmbedx509 -lmbedcrypto -lpthread -o "$1"
