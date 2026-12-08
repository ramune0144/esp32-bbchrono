#include <unity.h>

#include "shotmath.h"

using namespace shotmath;

static Params defaults() {
  Params p;
  return p;
}

void setUp(void) {}
void tearDown(void) {}

void test_500us_is_120mps(void) {
  Result r = compute(500.0, true, 58.0, 58.2, defaults());
  TEST_ASSERT_TRUE(r.ok());
  TEST_ASSERT_DOUBLE_WITHIN(0.12, 120.0, r.mps);
  TEST_ASSERT_DOUBLE_WITHIN(0.5, 393.70, r.fps);
  TEST_ASSERT_FALSE(r.suspect);
}

void test_range_edges(void) {
  Result fast = compute(240.0, true, 28.0, 28.1, defaults());
  TEST_ASSERT_TRUE(fast.ok());
  TEST_ASSERT_DOUBLE_WITHIN(0.25, 250.0, fast.mps);

  Result slow = compute(3000.0, true, 350.0, 352.0, defaults());
  TEST_ASSERT_TRUE(slow.ok());
  TEST_ASSERT_DOUBLE_WITHIN(0.02, 20.0, slow.mps);
}

void test_direction_symmetry(void) {
  Result ab = compute(500.0, true, 58.0, 58.0, defaults());
  Result ba = compute(500.0, false, 58.0, 58.0, defaults());
  TEST_ASSERT_DOUBLE_WITHIN(1e-9, ab.mps, ba.mps);
}

void test_offset_sign(void) {
  Params p = defaults();
  p.gate_offset_us = 2.0;
  TEST_ASSERT_DOUBLE_WITHIN(1e-9, 502.0, compute(500.0, true, 50, 50, p).dt_us);
  TEST_ASSERT_DOUBLE_WITHIN(1e-9, 498.0, compute(500.0, false, 50, 50, p).dt_us);
}

void test_gate_distance_scales(void) {
  Params p = defaults();
  p.gate_distance_mm = 61.0;
  Result r = compute(500.0, true, 58, 58, p);
  TEST_ASSERT_DOUBLE_WITHIN(0.01, 122.0, r.mps);
}

void test_energy(void) {
  TEST_ASSERT_DOUBLE_WITHIN(0.001, 1.800, jouleFromMps(120.0, 0.25));
  TEST_ASSERT_DOUBLE_WITHIN(0.001, 1.000, jouleFromMps(100.0, 0.20));
}

void test_rejects(void) {
  TEST_ASSERT_EQUAL_INT(REJ_NOISE, compute(19.0, true, 1, 1, defaults()).reject);
  TEST_ASSERT_EQUAL_INT(REJ_TOO_FAST, compute(100.0, true, 10, 10, defaults()).reject);
  TEST_ASSERT_EQUAL_INT(REJ_TOO_SLOW, compute(20000.0, true, 10, 10, defaults()).reject);
  TEST_ASSERT_TRUE(compute(500.0, true, 58, 58, defaults()).ok());
}

void test_shadow_suspect(void) {
  TEST_ASSERT_FALSE(shadowSuspect(58.0, 60.0, 0.40));
  TEST_ASSERT_FALSE(shadowSuspect(50.0, 70.0, 0.40));
  TEST_ASSERT_TRUE(shadowSuspect(40.0, 70.0, 0.40));
  TEST_ASSERT_TRUE(shadowSuspect(58.0, 0.0, 0.40));
  Result r = compute(500.0, true, 40.0, 70.0, defaults());
  TEST_ASSERT_TRUE(r.ok());
  TEST_ASSERT_TRUE(r.suspect);
}

void test_bb_shadow_check(void) {
  Params p = defaults();

  Result r = compute(500.0, true, 68.0, 68.0, p);
  TEST_ASSERT_TRUE(r.ok());
  TEST_ASSERT_FALSE(r.suspect);

  r = compute(500.0, true, 30.5, 30.5, p);
  TEST_ASSERT_TRUE(r.ok());

  p.speed_min_mps = 0.3;
  r = compute(120000.0, true, 30000.0, 30000.0, p);
  TEST_ASSERT_EQUAL(REJ_NOT_BB, r.reject);
  TEST_ASSERT_FALSE(r.ok());

  r = compute(50000.0, true, 68.0, 68.0, p);
  TEST_ASSERT_EQUAL(REJ_NOT_BB, r.reject);

  p.bb_check = false;
  r = compute(50000.0, true, 68.0, 68.0, p);
  TEST_ASSERT_TRUE(r.ok());
}

void test_slow_drop(void) {
  Params p = defaults();
  p.speed_min_mps = 0.3;
  const double dt = 60.0 / 1.6 * 1000.0;
  const double s1 = 6.0 / 1.40 * 1000.0 + 18.0;
  const double s2 = 6.0 / 1.78 * 1000.0 + 18.0;
  Result r = compute(dt, true, s1, s2, p);
  TEST_ASSERT_TRUE(r.ok());
  TEST_ASSERT_DOUBLE_WITHIN(0.01, 1.6, r.mps);
  TEST_ASSERT_FALSE(r.suspect);

  p.speed_min_mps = 5.0;
  r = compute(dt, true, s1, s2, p);
  TEST_ASSERT_EQUAL(REJ_TOO_SLOW, r.reject);
}

void test_shadow_chord_frac(void) {
  Params p = defaults();
  TEST_ASSERT_DOUBLE_WITHIN(0.01, 6.0 / 7.0, shadowChordFrac(68.0, 120.0, p));
  TEST_ASSERT_DOUBLE_WITHIN(0.001, 0.0, shadowChordFrac(10.0, 120.0, p));
}

void test_stats(void) {
  Accum a;
  const double v[5] = {100.0, 102.0, 98.0, 101.0, 99.0};
  for (int i = 0; i < 5; i++) a.add(v[i], jouleFromMps(v[i], 0.25));
  Stats s = a.stats();
  TEST_ASSERT_EQUAL_UINT32(5, s.n);
  TEST_ASSERT_DOUBLE_WITHIN(1e-9, 100.0, s.avg);
  TEST_ASSERT_DOUBLE_WITHIN(1e-9, 98.0, s.min);
  TEST_ASSERT_DOUBLE_WITHIN(1e-9, 102.0, s.max);
  TEST_ASSERT_DOUBLE_WITHIN(1e-9, 4.0, s.es);
  TEST_ASSERT_DOUBLE_WITHIN(1e-6, 1.5811388, s.sd);
  TEST_ASSERT_DOUBLE_WITHIN(1e-6, 1.2502500, s.avg_j);
}

void test_stats_empty_and_single(void) {
  Accum a;
  Stats s0 = a.stats();
  TEST_ASSERT_EQUAL_UINT32(0, s0.n);
  a.add(120.0, 1.8);
  Stats s1 = a.stats();
  TEST_ASSERT_EQUAL_UINT32(1, s1.n);
  TEST_ASSERT_DOUBLE_WITHIN(1e-9, 0.0, s1.sd);
  TEST_ASSERT_DOUBLE_WITHIN(1e-9, 0.0, s1.es);
}

void test_rof_40_per_second(void) {
  RofTracker r;
  uint64_t t = 1000000;
  for (int i = 0; i < 40; i++) { r.add(t, 500000ULL); t += 25000; }
  TEST_ASSERT_DOUBLE_WITHIN(0.05, 40.0, r.rps());
}

void test_rof_new_burst(void) {
  RofTracker r;
  r.add(1000000, 500000ULL);
  r.add(1025000, 500000ULL);
  TEST_ASSERT_DOUBLE_WITHIN(0.05, 40.0, r.rps());
  r.add(5000000, 500000ULL);
  TEST_ASSERT_DOUBLE_WITHIN(1e-9, 0.0, r.rps());
  r.add(5100000, 500000ULL);
  TEST_ASSERT_DOUBLE_WITHIN(0.05, 10.0, r.rps());
}

int main(int, char**) {
  UNITY_BEGIN();
  RUN_TEST(test_500us_is_120mps);
  RUN_TEST(test_range_edges);
  RUN_TEST(test_direction_symmetry);
  RUN_TEST(test_offset_sign);
  RUN_TEST(test_gate_distance_scales);
  RUN_TEST(test_energy);
  RUN_TEST(test_rejects);
  RUN_TEST(test_shadow_suspect);
  RUN_TEST(test_bb_shadow_check);
  RUN_TEST(test_slow_drop);
  RUN_TEST(test_shadow_chord_frac);
  RUN_TEST(test_stats);
  RUN_TEST(test_stats_empty_and_single);
  RUN_TEST(test_rof_40_per_second);
  RUN_TEST(test_rof_new_burst);
  return UNITY_END();
}
