#!/bin/sh
# Renders the test scenes with the device's code and compares them with the Lab's.
set -e
cd "$(dirname "$0")/.."
mkdir -p build/faces
node tools/gen_scenes.mjs
c++ -std=c++20 -O2 -Wall -Wextra -Wdouble-promotion -Wno-missing-field-initializers -Ilib/face lib/face/*.cpp tools/render_scenes.cpp -o build/render_scenes
build/render_scenes build/faces 1.3
node tools/compare_faces.mjs build/faces 1.3
