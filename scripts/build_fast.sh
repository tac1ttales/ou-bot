#!/usr/bin/env bash
# Builds the bot so that it thinks about a quarter faster than after a normal build. It builds twice:
# the first bot writes down which parts of its code run most, the second is arranged for that.
#
#   ./scripts/build_fast.sh
#
# The result is build/oubot, as always. It only runs on computers with the same kind of processor.
set -euo pipefail
cd "$(dirname "$0")/.."
jobs=$(nproc 2>/dev/null || echo 4)

# Only what the compiler made. The replays and the server that scripts/weekly.sh keeps in build/ stay.
clean() { rm -rf build/CMakeFiles build/CMakeCache.txt; }
clean
cmake -S . -B build -DOUBOT_NATIVE=ON -DOUBOT_PROFILE=make
if ! grep -q 'CMAKE_CXX_COMPILER_ID "GNU"' build/CMakeFiles/*/CMakeCXXCompiler.cmake; then
    echo "This way of building needs the compiler g++. Building the normal way instead."
    clean
    cmake -S . -B build -DOUBOT_NATIVE=ON
    cmake --build build -j"$jobs"
    exit
fi
echo "Step 1 of 3: building a bot that watches itself"
cmake --build build -j"$jobs" --target oubot
echo "Step 2 of 3: letting it think (about 10 seconds)"
./build/oubot speed --steps 3000 > /dev/null
echo "Step 3 of 3: building the fast bot"
cmake -S . -B build -DOUBOT_PROFILE=use > /dev/null
cmake --build build -j"$jobs"
./build/oubot speed
