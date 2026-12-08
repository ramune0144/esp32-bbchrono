#pragma once

#include <stdint.h>

namespace oled {

constexpr int W = 128;
constexpr int H = 64;
constexpr int PAGES = H / 8;
constexpr int FONT_W = 5;
constexpr int FONT_H = 7;
constexpr int FONT_GAP = 1;

class Canvas {
 public:
  uint8_t buf[W * PAGES];
  uint8_t dirty = 0;

  void clear();
  void pixel(int x, int y, bool on = true);
  void fill(int x, int y, int w, int h, bool on = true);
  void hline(int y, int x0 = 0, int x1 = W - 1, bool on = true);
  void frame(int x, int y, int w, int h, bool on = true);

  int text(int x, int y, const char* s, int scale = 1, bool on = true);
  int textRight(int xr, int y, const char* s, int scale = 1, bool on = true);
  int textCenter(int x0, int x1, int y, const char* s, int scale = 1,
                 bool on = true);
  static int textWidth(const char* s, int scale = 1);
  static int textHeight(int scale = 1) { return FONT_H * scale; }

  bool pixelAt(int x, int y) const;
  void markAll() { dirty = 0xFF; }
  void clearDirty() { dirty = 0; }
};

bool haveGlyph(char c);

}
