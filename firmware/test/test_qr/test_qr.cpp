#include <string.h>
#include <unity.h>

#include "qr_golden.h"
#include "qr_lite.h"

void setUp(void) {}
void tearDown(void) {}

void test_golden_matrices(void) {
  for (int k = 0; k < QR_GOLDEN_COUNT; k++) {
    const QrGolden& g = QR_GOLDENS[k];
    qrlite::Qr q;
    TEST_ASSERT_TRUE(qrlite::encode(g.text, q));
    TEST_ASSERT_EQUAL_INT(g.version, q.version);
    TEST_ASSERT_EQUAL_INT(g.mask, q.mask);
    TEST_ASSERT_EQUAL_INT(g.size, q.size);
    for (int y = 0; y < q.size; y++) {
      for (int x = 0; x < q.size; x++) {
        int want = g.rows[y][x] == '1' ? 1 : 0;
        int got = q.get(x, y) ? 1 : 0;
        if (want != got) {
          TEST_ASSERT_EQUAL_INT(want, got);
          return;
        }
      }
    }
  }
}

void test_structure(void) {
  qrlite::Qr q;
  TEST_ASSERT_TRUE(qrlite::encode("WIFI:T:WPA;S:Chrono-0000;P:ABCDEFGH;;", q));
  const int n = q.size;
  const int corners[3][2] = {{0, 0}, {n - 7, 0}, {0, n - 7}};
  for (int c = 0; c < 3; c++) {
    int ox = corners[c][0], oy = corners[c][1];
    TEST_ASSERT_TRUE(q.get(ox + 0, oy + 0));
    TEST_ASSERT_TRUE(q.get(ox + 6, oy + 6));
    TEST_ASSERT_TRUE(q.get(ox + 3, oy + 3));
    TEST_ASSERT_FALSE(q.get(ox + 1, oy + 1));
  }
  for (int i = 8; i < n - 8; i++) {
    TEST_ASSERT_EQUAL_INT((i % 2) == 0 ? 1 : 0, q.get(i, 6) ? 1 : 0);
    TEST_ASSERT_EQUAL_INT((i % 2) == 0 ? 1 : 0, q.get(6, i) ? 1 : 0);
  }
  TEST_ASSERT_TRUE(q.get(8, 4 * q.version + 9));
}

void test_version_selection(void) {
  qrlite::Qr q;
  char buf[200];
  const int caps[7] = {0, 17, 32, 53, 78, 106, 134};
  for (int v = 1; v <= 6; v++) {
    memset(buf, 'x', caps[v]);
    buf[caps[v]] = 0;
    TEST_ASSERT_TRUE(qrlite::encode(buf, q));
    TEST_ASSERT_EQUAL_INT(v, q.version);
    TEST_ASSERT_EQUAL_INT(4 * v + 17, q.size);
  }
  memset(buf, 'x', 135);
  buf[135] = 0;
  TEST_ASSERT_FALSE(qrlite::encode(buf, q));
}

int main(int, char**) {
  UNITY_BEGIN();
  RUN_TEST(test_golden_matrices);
  RUN_TEST(test_structure);
  RUN_TEST(test_version_selection);
  return UNITY_END();
}
