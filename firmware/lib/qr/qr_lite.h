#pragma once

#include <stddef.h>
#include <stdint.h>

namespace qrlite {

const int MAX_VERSION = 6;
const int MAX_SIZE    = 4 * MAX_VERSION + 17;
const int MAX_BYTES   = 134;

struct Qr {
  int     version = 0;
  int     size    = 0;
  int     mask    = 0;
  uint8_t mod[MAX_SIZE * MAX_SIZE] = {0};

  bool get(int x, int y) const {
    if (x < 0 || y < 0 || x >= size || y >= size) return false;
    return mod[y * size + x] != 0;
  }
};

bool encode(const uint8_t* data, size_t len, Qr& out);
bool encode(const char* text, Qr& out);

}
