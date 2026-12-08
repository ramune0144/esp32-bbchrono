#include "oled_gfx.h"

namespace oled {
namespace {

struct Glyph {
  char c;
  uint8_t row[FONT_H];
};

const Glyph FONT[] = {
  {' ', {0, 0, 0, 0, 0, 0, 0}},
  {'0', {0b01110, 0b10001, 0b10011, 0b10101, 0b11001, 0b10001, 0b01110}},
  {'1', {0b00100, 0b01100, 0b00100, 0b00100, 0b00100, 0b00100, 0b01110}},
  {'2', {0b01110, 0b10001, 0b00001, 0b00010, 0b00100, 0b01000, 0b11111}},
  {'3', {0b11111, 0b00010, 0b00100, 0b00010, 0b00001, 0b10001, 0b01110}},
  {'4', {0b00010, 0b00110, 0b01010, 0b10010, 0b11111, 0b00010, 0b00010}},
  {'5', {0b11111, 0b10000, 0b11110, 0b00001, 0b00001, 0b10001, 0b01110}},
  {'6', {0b00110, 0b01000, 0b10000, 0b11110, 0b10001, 0b10001, 0b01110}},
  {'7', {0b11111, 0b00001, 0b00010, 0b00100, 0b01000, 0b01000, 0b01000}},
  {'8', {0b01110, 0b10001, 0b10001, 0b01110, 0b10001, 0b10001, 0b01110}},
  {'9', {0b01110, 0b10001, 0b10001, 0b01111, 0b00001, 0b00010, 0b01100}},
  {'A', {0b00100, 0b01010, 0b10001, 0b10001, 0b11111, 0b10001, 0b10001}},
  {'B', {0b11110, 0b10001, 0b10001, 0b11110, 0b10001, 0b10001, 0b11110}},
  {'C', {0b01110, 0b10001, 0b10000, 0b10000, 0b10000, 0b10001, 0b01110}},
  {'D', {0b11110, 0b10001, 0b10001, 0b10001, 0b10001, 0b10001, 0b11110}},
  {'E', {0b11111, 0b10000, 0b10000, 0b11110, 0b10000, 0b10000, 0b11111}},
  {'F', {0b11111, 0b10000, 0b10000, 0b11110, 0b10000, 0b10000, 0b10000}},
  {'G', {0b01110, 0b10001, 0b10000, 0b10111, 0b10001, 0b10001, 0b01111}},
  {'H', {0b10001, 0b10001, 0b10001, 0b11111, 0b10001, 0b10001, 0b10001}},
  {'I', {0b01110, 0b00100, 0b00100, 0b00100, 0b00100, 0b00100, 0b01110}},
  {'J', {0b00111, 0b00010, 0b00010, 0b00010, 0b00010, 0b10010, 0b01100}},
  {'K', {0b10001, 0b10010, 0b10100, 0b11000, 0b10100, 0b10010, 0b10001}},
  {'L', {0b10000, 0b10000, 0b10000, 0b10000, 0b10000, 0b10000, 0b11111}},
  {'M', {0b10001, 0b11011, 0b10101, 0b10101, 0b10001, 0b10001, 0b10001}},
  {'N', {0b10001, 0b10001, 0b11001, 0b10101, 0b10011, 0b10001, 0b10001}},
  {'O', {0b01110, 0b10001, 0b10001, 0b10001, 0b10001, 0b10001, 0b01110}},
  {'P', {0b11110, 0b10001, 0b10001, 0b11110, 0b10000, 0b10000, 0b10000}},
  {'Q', {0b01110, 0b10001, 0b10001, 0b10001, 0b10101, 0b10011, 0b01101}},
  {'R', {0b11110, 0b10001, 0b10001, 0b11110, 0b10100, 0b10010, 0b10001}},
  {'S', {0b01111, 0b10000, 0b10000, 0b01110, 0b00001, 0b00001, 0b11110}},
  {'T', {0b11111, 0b00100, 0b00100, 0b00100, 0b00100, 0b00100, 0b00100}},
  {'U', {0b10001, 0b10001, 0b10001, 0b10001, 0b10001, 0b10001, 0b01110}},
  {'V', {0b10001, 0b10001, 0b10001, 0b10001, 0b10001, 0b01010, 0b00100}},
  {'W', {0b10001, 0b10001, 0b10001, 0b10101, 0b10101, 0b11011, 0b10001}},
  {'X', {0b10001, 0b10001, 0b01010, 0b00100, 0b01010, 0b10001, 0b10001}},
  {'Y', {0b10001, 0b10001, 0b01010, 0b00100, 0b00100, 0b00100, 0b00100}},
  {'Z', {0b11111, 0b00001, 0b00010, 0b00100, 0b01000, 0b10000, 0b11111}},
  {'.', {0, 0, 0, 0, 0, 0b01100, 0b01100}},
  {',', {0, 0, 0, 0, 0b01100, 0b01100, 0b00100}},
  {':', {0, 0b01100, 0b01100, 0, 0b01100, 0b01100, 0}},
  {'-', {0, 0, 0, 0b11111, 0, 0, 0}},
  {'_', {0, 0, 0, 0, 0, 0, 0b11111}},
  {'/', {0b00001, 0b00010, 0b00010, 0b00100, 0b01000, 0b01000, 0b10000}},
  {'+', {0, 0b00100, 0b00100, 0b11111, 0b00100, 0b00100, 0}},
  {'=', {0, 0, 0b11111, 0, 0b11111, 0, 0}},
  {'>', {0b10000, 0b01000, 0b00100, 0b00010, 0b00100, 0b01000, 0b10000}},
  {'<', {0b00010, 0b00100, 0b01000, 0b10000, 0b01000, 0b00100, 0b00010}},
  {'%', {0b11001, 0b11010, 0b00010, 0b00100, 0b01000, 0b01011, 0b10011}},
  {'*', {0, 0b01010, 0b00100, 0b11111, 0b00100, 0b01010, 0}},
  {'!', {0b00100, 0b00100, 0b00100, 0b00100, 0b00100, 0, 0b00100}},
  {'?', {0b01110, 0b10001, 0b00001, 0b00110, 0b00100, 0, 0b00100}},
  {'(', {0b00010, 0b00100, 0b01000, 0b01000, 0b01000, 0b00100, 0b00010}},
  {')', {0b01000, 0b00100, 0b00010, 0b00010, 0b00010, 0b00100, 0b01000}},
  {'#', {0b01010, 0b11111, 0b01010, 0b01010, 0b01010, 0b11111, 0b01010}},
};
constexpr int NGLYPH = (int)(sizeof(FONT) / sizeof(FONT[0]));

char upper(char c) { return (c >= 'a' && c <= 'z') ? (char)(c - 'a' + 'A') : c; }

const Glyph* find(char c) {
  const char u = upper(c);
  for (int i = 0; i < NGLYPH; i++) {
    if (FONT[i].c == u) return &FONT[i];
  }
  return nullptr;
}

}

bool haveGlyph(char c) { return find(c) != nullptr; }

void Canvas::clear() {
  for (int i = 0; i < W * PAGES; i++) buf[i] = 0;
  dirty = 0xFF;
}

void Canvas::pixel(int x, int y, bool on) {
  if (x < 0 || x >= W || y < 0 || y >= H) return;
  const int page = y >> 3;
  const uint8_t mask = (uint8_t)(1u << (y & 7));
  uint8_t& b = buf[page * W + x];
  const uint8_t was = b;
  if (on) b |= mask; else b = (uint8_t)(b & ~mask);
  if (b != was) dirty |= (uint8_t)(1u << page);
}

bool Canvas::pixelAt(int x, int y) const {
  if (x < 0 || x >= W || y < 0 || y >= H) return false;
  return (buf[(y >> 3) * W + x] & (1u << (y & 7))) != 0;
}

void Canvas::fill(int x, int y, int w, int h, bool on) {
  for (int j = 0; j < h; j++) {
    for (int i = 0; i < w; i++) pixel(x + i, y + j, on);
  }
}

void Canvas::hline(int y, int x0, int x1, bool on) {
  for (int x = x0; x <= x1; x++) pixel(x, y, on);
}

void Canvas::frame(int x, int y, int w, int h, bool on) {
  if (w <= 0 || h <= 0) return;
  for (int i = 0; i < w; i++) { pixel(x + i, y, on); pixel(x + i, y + h - 1, on); }
  for (int j = 0; j < h; j++) { pixel(x, y + j, on); pixel(x + w - 1, y + j, on); }
}

int Canvas::textWidth(const char* s, int scale) {
  if (!s || scale < 1) return 0;
  int n = 0;
  for (const char* p = s; *p; p++) n++;
  if (n == 0) return 0;
  return n * FONT_W * scale + (n - 1) * FONT_GAP * scale;
}

int Canvas::text(int x, int y, const char* s, int scale, bool on) {
  if (!s || scale < 1) return x;
  for (const char* p = s; *p; p++) {
    const Glyph* g = find(*p);
    if (g) {
      for (int r = 0; r < FONT_H; r++) {
        const uint8_t row = g->row[r];
        for (int c = 0; c < FONT_W; c++) {
          if (!(row & (1u << (FONT_W - 1 - c)))) continue;
          for (int dy = 0; dy < scale; dy++) {
            for (int dx = 0; dx < scale; dx++) {
              pixel(x + c * scale + dx, y + r * scale + dy, on);
            }
          }
        }
      }
    }
    x += (FONT_W + FONT_GAP) * scale;
  }
  return x;
}

int Canvas::textRight(int xr, int y, const char* s, int scale, bool on) {
  return text(xr - textWidth(s, scale) + 1, y, s, scale, on);
}

int Canvas::textCenter(int x0, int x1, int y, const char* s, int scale, bool on) {
  const int w = textWidth(s, scale);
  return text(x0 + ((x1 - x0 + 1) - w) / 2, y, s, scale, on);
}

}
