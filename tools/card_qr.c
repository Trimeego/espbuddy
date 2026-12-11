// Prints a QR code for its argument as rows of 0 and 1, for tools/card.mjs. Uses the device's own QR library.
#include <stdio.h>

#include "qrcodegen.h"

int main(int argc, char **argv) {
  static uint8_t qr[qrcodegen_BUFFER_LEN_MAX], temp[qrcodegen_BUFFER_LEN_MAX];
  if (argc != 2 || !qrcodegen_encodeText(argv[1], temp, qr, qrcodegen_Ecc_MEDIUM, qrcodegen_VERSION_MIN, qrcodegen_VERSION_MAX,
                                         qrcodegen_Mask_AUTO, true))
    return 1;
  int size = qrcodegen_getSize(qr);
  for (int y = 0; y < size; y++) {
    for (int x = 0; x < size; x++) putchar(qrcodegen_getModule(qr, x, y) ? '1' : '0');
    putchar('\n');
  }
  return 0;
}
