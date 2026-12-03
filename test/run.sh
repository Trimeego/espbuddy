#!/bin/sh
# Builds the device's face code on the Mac and compares it with the Lab. See faces.mjs.
set -e
cd "$(dirname "$0")/.."
mkdir -p build
python3 tools/gen_vocabulary.py
c++ -std=c++20 -O2 -Wall -Wextra -Wdouble-promotion -Wno-missing-field-initializers -Ilib/face lib/face/*.cpp test/face_tool.cpp -o build/face_tool
exec node test/faces.mjs "$@"
