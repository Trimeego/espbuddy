#!/bin/sh
# Builds the device's face code on the Mac and compares it with the Lab. See faces.mjs. Needs one firmware build first, for ArduinoJson.
set -e
cd "$(dirname "$0")/.."
mkdir -p build
python3 tools/gen_vocabulary.py
python3 tools/gen_time_zones.py
FLAGS="-std=c++20 -O2 -Wall -Wextra -Wdouble-promotion -Wno-missing-field-initializers -Ilib/face -Ilib/recipe -Ilib/characters -Ilib/director -Ilib/network -Ilib/settings -Ilib/weather -Ilib/qr -Ilib/mcp -Ilib/updates -Ilib/sky -Ilib/games -Ilib/sound -isystem .pio/libdeps/device/ArduinoJson/src"
c++ $FLAGS lib/face/*.cpp test/face_tool.cpp -o build/face_tool
cc -O2 -c lib/qr/qrcodegen.c -o build/qrcodegen.o
c++ -std=c++20 -O2 -w -c lib/sky/SGP4.cpp -o build/sgp4.o  # vendored, so its warnings are not ours
for name in characters director first_run games mcp network sky updates weather; do
  c++ $FLAGS lib/face/*.cpp lib/recipe/*.cpp lib/characters/*.cpp lib/director/*.cpp lib/network/*.cpp lib/settings/*.cpp lib/weather/*.cpp lib/mcp/*.cpp lib/updates/*.cpp lib/sky/sky.cpp lib/sky/events.cpp lib/games/*.cpp lib/sound/*.cpp lib/qr/qr.cpp build/qrcodegen.o build/sgp4.o test/${name}_test.cpp -o build/${name}_test
  build/${name}_test
done
c++ $FLAGS lib/sound/*.cpp test/sound_test.cpp -o build/sound_test
build/sound_test
node test/conversations_check.mjs
node test/conversations_page.mjs
exec node test/faces.mjs "$@"
