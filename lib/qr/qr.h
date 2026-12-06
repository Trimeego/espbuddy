// QR codes, from Nayuki's QR Code generator (MIT, see THIRD_PARTY.md).
#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace qr {

// The modules of a QR code for `text`, row by row, 1 for dark, with low error correction so it stays small.
// Sets `size` to its width in modules. False if the text is too long.
bool encode(const std::string &text, std::vector<uint8_t> &dark, int &size);

}  // namespace qr
