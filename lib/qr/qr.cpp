#include "qr.h"

#include "qrcodegen.h"

namespace qr {

bool encode(const std::string &text, std::vector<uint8_t> &dark, int &size) {
  constexpr int kMost = 10;  // 57 modules, plenty for a Wi-Fi network or an address
  uint8_t code[qrcodegen_BUFFER_LEN_FOR_VERSION(kMost)], work[qrcodegen_BUFFER_LEN_FOR_VERSION(kMost)];
  if (!qrcodegen_encodeText(text.c_str(), work, code, qrcodegen_Ecc_LOW, qrcodegen_VERSION_MIN, kMost, qrcodegen_Mask_AUTO, true)) return false;
  size = qrcodegen_getSize(code);
  dark.resize(static_cast<size_t>(size * size));
  for (int y = 0; y < size; y++)
    for (int x = 0; x < size; x++) dark[static_cast<size_t>(y * size + x)] = qrcodegen_getModule(code, x, y);
  return true;
}

}  // namespace qr
