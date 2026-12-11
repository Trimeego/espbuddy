// Reads and writes characters as JSON.
#pragma once
#include <ArduinoJson.h>

#include <string>
#include <vector>

#include "vocabulary.gen.h"

// Something wrong with a value someone sent.
struct Problem {
  std::string field, message;
  bool unknown = false;  // the field does not exist, which is harmless
};

// Changes `character` as `in` says (parts, layout, palette, personality and sound). Invalid values are skipped and
// out-of-range numbers are limited; both are reported.
void read_recipe(JsonObjectConst in, face::Character &character, std::vector<Problem> &problems);

void write_recipe(const face::Character &character, JsonObject out);

// Reads a number, limited to the range. False, with `out` unchanged, if it is not a number.
bool read_number(JsonVariantConst value, const std::string &field, double min, double max, double &out,
                 std::vector<Problem> &problems);
