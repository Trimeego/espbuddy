#!/bin/sh
# Builds the device's face code on the Mac and compares it with the Lab. See faces.mjs. Needs one firmware build first, for ArduinoJson.
set -e
cd "$(dirname "$0")/.."
mkdir -p build
python3 tools/gen_vocabulary.py
FLAGS="-std=c++20 -O2 -Wall -Wextra -Wdouble-promotion -Wno-missing-field-initializers -Ilib/face -Ilib/recipe -Ilib/director -isystem .pio/libdeps/device/ArduinoJson/src"
c++ $FLAGS lib/face/*.cpp test/face_tool.cpp -o build/face_tool
c++ $FLAGS lib/face/*.cpp lib/recipe/*.cpp lib/director/*.cpp test/director_test.cpp -o build/director_test
build/director_test
exec node test/faces.mjs "$@"
