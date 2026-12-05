#!/bin/sh
# Builds the device's face code on the Mac and compares it with the Lab. See faces.mjs. Needs one firmware build first, for ArduinoJson.
set -e
cd "$(dirname "$0")/.."
mkdir -p build
python3 tools/gen_vocabulary.py
python3 tools/gen_time_zones.py
FLAGS="-std=c++20 -O2 -Wall -Wextra -Wdouble-promotion -Wno-missing-field-initializers -Ilib/face -Ilib/recipe -Ilib/characters -Ilib/director -Ilib/network -Ilib/settings -Ilib/weather -isystem .pio/libdeps/device/ArduinoJson/src"
c++ $FLAGS lib/face/*.cpp test/face_tool.cpp -o build/face_tool
for name in characters director network weather; do
  c++ $FLAGS lib/face/*.cpp lib/recipe/*.cpp lib/characters/*.cpp lib/director/*.cpp lib/network/*.cpp lib/settings/*.cpp lib/weather/*.cpp test/${name}_test.cpp -o build/${name}_test
  build/${name}_test
done
exec node test/faces.mjs "$@"
