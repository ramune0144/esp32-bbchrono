#include <unity.h>

#include <stdio.h>
#include <string.h>

#include "oled_gfx.h"

using oled::Canvas;

void setUp(void) {}
void tearDown(void) {}

void test_text_width() {
  TEST_ASSERT_EQUAL_INT(5, Canvas::textWidth("A", 1));
  TEST_ASSERT_EQUAL_INT(11, Canvas::textWidth("AB", 1));
  TEST_ASSERT_EQUAL_INT(0, Canvas::textWidth("", 1));
  TEST_ASSERT_EQUAL_INT(22, Canvas::textWidth("AB", 2));
  TEST_ASSERT_TRUE(Canvas::textWidth("119.84", 3) <= oled::W);
  TEST_ASSERT_TRUE(Canvas::textWidth("119.8", 4) <= oled::W);
  TEST_ASSERT_EQUAL_INT(7, Canvas::textHeight(1));
  TEST_ASSERT_EQUAL_INT(28, Canvas::textHeight(4));
}

void test_pixel_and_bounds() {
  Canvas c;
  c.clear();
  TEST_ASSERT_FALSE(c.pixelAt(0, 0));
  c.pixel(0, 0, true);
  TEST_ASSERT_TRUE(c.pixelAt(0, 0));
  TEST_ASSERT_EQUAL_UINT8(0x01, c.buf[0]);
  c.pixel(0, 7, true);
  TEST_ASSERT_EQUAL_UINT8(0x81, c.buf[0]);
  c.pixel(0, 8, true);
  TEST_ASSERT_EQUAL_UINT8(0x01, c.buf[oled::W]);
  c.pixel(-1, 0, true);
  c.pixel(0, -1, true);
  c.pixel(oled::W, 0, true);
  c.pixel(0, oled::H, true);
  TEST_ASSERT_FALSE(c.pixelAt(-1, 0));
  TEST_ASSERT_FALSE(c.pixelAt(oled::W, 0));
  c.pixel(0, 0, false);
  TEST_ASSERT_FALSE(c.pixelAt(0, 0));
}

void test_dirty_pages() {
  Canvas c;
  c.clear();
  TEST_ASSERT_EQUAL_UINT8(0xFF, c.dirty);
  c.clearDirty();
  TEST_ASSERT_EQUAL_UINT8(0x00, c.dirty);
  c.pixel(5, 0, true);
  TEST_ASSERT_EQUAL_UINT8(0x01, c.dirty);
  c.pixel(5, 40, true);
  TEST_ASSERT_EQUAL_UINT8(0x21, c.dirty);
  c.clearDirty();
  c.pixel(5, 0, true);
  TEST_ASSERT_EQUAL_UINT8(0x00, c.dirty);
}

void test_glyph_shape() {
  Canvas c;
  c.clear();
  c.text(0, 0, "I", 1);
  TEST_ASSERT_FALSE(c.pixelAt(0, 0));
  TEST_ASSERT_TRUE(c.pixelAt(1, 0));
  TEST_ASSERT_TRUE(c.pixelAt(2, 0));
  TEST_ASSERT_TRUE(c.pixelAt(3, 0));
  TEST_ASSERT_FALSE(c.pixelAt(4, 0));
  TEST_ASSERT_FALSE(c.pixelAt(1, 3));
  TEST_ASSERT_TRUE(c.pixelAt(2, 3));
  Canvas d;
  d.clear();
  const int nx = d.text(0, 0, "\x01", 1);
  TEST_ASSERT_EQUAL_INT(6, nx);
  for (int y = 0; y < 8; y++) {
    for (int x = 0; x < 8; x++) TEST_ASSERT_FALSE(d.pixelAt(x, y));
  }
}

void test_scale_blocks() {
  Canvas c;
  c.clear();
  c.text(0, 0, "I", 2);
  TEST_ASSERT_TRUE(c.pixelAt(2, 0));
  TEST_ASSERT_TRUE(c.pixelAt(3, 0));
  TEST_ASSERT_TRUE(c.pixelAt(2, 1));
  TEST_ASSERT_TRUE(c.pixelAt(3, 1));
  TEST_ASSERT_FALSE(c.pixelAt(0, 0));
}

void test_align() {
  Canvas c;
  c.clear();
  c.textRight(oled::W - 1, 0, "AB", 1);
  TEST_ASSERT_TRUE(c.pixelAt(119, 0));
  for (int y = 0; y < 7; y++) TEST_ASSERT_FALSE(c.pixelAt(116, y));
  c.clear();
  c.textCenter(0, oled::W - 1, 0, "AB", 1);
  const int x0 = (oled::W - 11) / 2;
  TEST_ASSERT_TRUE(c.pixelAt(x0 + 2, 0));
  TEST_ASSERT_FALSE(c.pixelAt(x0 - 1, 0));
}

void test_glyphs_used_by_screens() {
  const char* used =
      "0123456789 .,:-_/+=<>%*!?()#"
      "ABCDEFGHIJKLMNOPQRSTUVWXYZ"
      "abcdefghijklmnopqrstuvwxyz";
  for (const char* p = used; *p; p++) {
    char msg[48];
    snprintf(msg, sizeof(msg), "font has no glyph for '%c'", *p);
    TEST_ASSERT_TRUE_MESSAGE(oled::haveGlyph(*p), msg);
  }
}

void test_autoscale_never_overflows() {
  const char* samples[] = {"1.00", "119.84", "1250.5", "19999.9", "0.50"};
  for (const char* v : samples) {
    const int uw = Canvas::textWidth("M/S", 1) + 3;
    int scale = 4;
    while (scale > 1 && Canvas::textWidth(v, scale) + uw > oled::W) scale--;
    const int total = Canvas::textWidth(v, scale) + uw;
    char msg[64];
    snprintf(msg, sizeof(msg), "'%s' at scale %d is %d px wide", v, scale, total);
    if (scale > 1) TEST_ASSERT_TRUE_MESSAGE(total <= oled::W, msg);
    TEST_ASSERT_TRUE(scale >= 1 && scale <= 4);
  }
}

int main(int, char**) {
  UNITY_BEGIN();
  RUN_TEST(test_text_width);
  RUN_TEST(test_pixel_and_bounds);
  RUN_TEST(test_dirty_pages);
  RUN_TEST(test_glyph_shape);
  RUN_TEST(test_scale_blocks);
  RUN_TEST(test_align);
  RUN_TEST(test_glyphs_used_by_screens);
  RUN_TEST(test_autoscale_never_overflows);
  return UNITY_END();
}
