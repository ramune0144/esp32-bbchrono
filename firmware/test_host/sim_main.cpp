#include <Arduino.h>
#include <stdio.h>

#include "config.h"
#include "gates.h"
#include "measure.h"
#include "proto.h"
#include "storage.h"

extern uint64_t sim_now_us;
extern uint32_t sim_cycles;
extern uint32_t sim_gpio_in;

static int g_fail = 0, g_checks = 0;

#define CHECK(cond, ...) do { g_checks++; if (!(cond)) { \
    g_fail++; printf("  FAIL (line %d): ", __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

static void near(const char* what, double got, double want, double tol) {
  g_checks++;
  double d = got - want; if (d < 0) d = -d;
  if (d > tol) { g_fail++; printf("  FAIL %s: got %.4f want %.4f (+/-%.4f)\n", what, got, want, tol); }
}

static void advance(double us) {
  sim_now_us += (uint64_t)(us + 0.5);
  sim_cycles += (uint32_t)(us * CHRONO_TICKS_PER_US + 0.5);
}

static void setLevel(int pin, bool high) {
  if (high) sim_gpio_in |= (1u << pin);
  else      sim_gpio_in &= ~(1u << pin);
}

static void edge(uint8_t gate, bool blocked) {
  int pin = (gate == GATE_A) ? PIN_RX_DIG_A : PIN_RX_DIG_B;
  setLevel(pin, blocked == gates::blockedLevel());
  gates::hostIsr(gate);
}

struct Drain { int shots = 0; int rejects = 0; Shot last; };

static Drain drain() {
  Drain d;
  RawEvent ev;
  Shot s;
  shotmath::Reject rej;
  gates::poll();
  while (gates::pop(ev)) {
    if (measure::process(ev, s, rej)) { d.shots++; d.last = s; }
    else d.rejects++;
  }
  return d;
}

static Drain runFor(double us) {
  Drain total;
  double left = us;
  while (left > 0) {
    double step = left > 1000 ? 1000 : left;
    advance(step);
    Drain d = drain();
    total.shots += d.shots;
    total.rejects += d.rejects;
    if (d.shots) total.last = d.last;
    left -= step;
  }
  return total;
}

static Drain fireShot(double dt_us, double sh1_us, double sh2_us, bool aToB) {
  uint8_t first  = aToB ? GATE_A : GATE_B;
  uint8_t second = aToB ? GATE_B : GATE_A;
  edge(first, true);
  advance(sh1_us);
  edge(first, false);
  advance(dt_us - sh1_us);
  edge(second, true);
  advance(sh2_us);
  edge(second, false);
  return runFor(2000);
}

static void settle() { runFor(8000); }

static void test_basic_speed() {
  printf("[1] 500.0 us over 60.00 mm must read 120.00 m/s both ways\n");
  measure::clear();
  Drain d = fireShot(500.0, 58.0, 58.2, true);
  CHECK(d.shots == 1, "expected 1 shot, got %d (reject %d)", d.shots, d.rejects);
  near("A>B m/s", d.last.mps, 120.0, 0.12);
  near("A>B fps", d.last.fps, 393.70, 0.5);
  near("A>B dt", d.last.dt_us, 500.0, 0.05);
  near("A>B joule", d.last.joule, 1.800, 0.01);
  CHECK(d.last.dirAtoB, "direction should be A>B");
  CHECK(!d.last.suspect, "should not be flagged suspect");
  settle();

  Drain r = fireShot(500.0, 58.0, 58.2, false);
  CHECK(r.shots == 1, "reverse direction should give 1 shot, got %d", r.shots);
  near("B>A m/s", r.last.mps, 120.0, 0.12);
  CHECK(!r.last.dirAtoB, "direction should be B>A");
  near("difference between directions (m/s)", r.last.mps, d.last.mps, 0.001);
  settle();
  printf("    sample serial line: %s\n", proto::csvLine(r.last).c_str());
  printf("    sample JSON       : %s\n", proto::shotJson(r.last).c_str());
}

static void test_range_edges() {
  printf("[2] speed range edges: 240 us (250 m/s) and 3000 us (20 m/s)\n");
  measure::clear();
  Drain fast = fireShot(240.0, 28.0, 28.0, true);
  CHECK(fast.shots == 1, "240 us should be measured");
  near("250 m/s", fast.last.mps, 250.0, 0.25);
  settle();
  Drain slow = fireShot(3000.0, 350.0, 352.0, true);
  CHECK(slow.shots == 1, "3000 us should be measured, not time out");
  near("20 m/s", slow.last.mps, 20.0, 0.02);
  settle();
}

static void test_missed_gate() {
  printf("[3] feed one gate only -> no record + error counted\n");
  measure::clear();
  uint32_t err0 = gates::errorCount();
  edge(GATE_A, true);
  advance(60.0);
  edge(GATE_A, false);
  Drain d = runFor((uint32_t)gates::secondGateTimeoutUs() + 2000);
  CHECK(d.shots == 0, "should record no shot, got %d", d.shots);
  CHECK(d.rejects == 1, "should count 1 rejected shot (got %d)", d.rejects);
  CHECK(gates::errorCount() == err0 + 1, "gate error should go up by 1");
  settle();
  Drain ok = fireShot(500.0, 58.0, 58.0, true);
  CHECK(ok.shots == 1, "must measure the next shot after the timeout");
  settle();
}

static void test_noise_both_gates() {
  printf("[4] both gates trigger together (<20 us) -> treated as noise\n");
  measure::clear();
  edge(GATE_A, true);
  advance(5.0);
  edge(GATE_B, true);
  advance(30.0);
  edge(GATE_A, false);
  advance(5.0);
  edge(GATE_B, false);
  Drain d = runFor(2000);
  CHECK(d.shots == 0, "should not record a shot");
  CHECK(d.rejects == 1, "should be rejected as noise");
  settle();
}

static void test_shadow_suspect() {
  printf("[5] shadows more than 40%% apart -> suspect flag\n");
  measure::clear();
  Drain d = fireShot(500.0, 40.0, 75.0, true);
  CHECK(d.shots == 1, "the shot is still recorded");
  CHECK(d.last.suspect, "should be flagged suspect");
  settle();
}

static void test_burst_40_per_second() {
  printf("[6] 40 shots/s for 10 s -> none dropped and ROF = 40\n");
  measure::clear();
  Serial.quiet = true;
  int total = 0;
  for (int i = 0; i < 400; i++) {
    Drain d = fireShot(500.0, 58.0, 58.1, true);
    total += d.shots;
    Drain rest = runFor(25000.0 - 2000.0 - 500.0 - 58.1);
    total += rest.shots;
  }
  Serial.quiet = false;
  CHECK(total == 400, "expected all 400 shots, got %d", total);
  CHECK(measure::totalShots() == 400, "stats should count 400 shots (got %u)", measure::totalShots());
  near("ROF", measure::rof(), 40.0, 0.2);
  shotmath::Stats st = measure::stats();
  near("avg m/s", st.avg, 120.0, 0.12);
  near("SD", st.sd, 0.0, 0.01);
  CHECK(measure::count() == HISTORY_SIZE, "ring buffer should hold the last %d shots (got %d)",
        HISTORY_SIZE, measure::count());
  settle();
}

static void test_beam_blocked() {
  printf("[7] hold a gate blocked -> beam blocked state, then back to normal\n");
  measure::clear();
  edge(GATE_A, true);
  runFor(600000);
  CHECK(gates::beamBlockedTooLong(), "should report beam blocked");
  edge(GATE_A, false);
  runFor(20000);
  CHECK(!gates::beamBlockedTooLong(), "should go back to normal once clear");
  settle();
  Drain ok = fireShot(500.0, 58.0, 58.0, true);
  CHECK(ok.shots == 1, "must measure again after the obstruction is removed");
  settle();
}

static void test_gate_distance_setting() {
  printf("[8] change the gate spacing and the speed must scale with it\n");
  measure::clear();
  String err;
  CHECK(storage::setValue("gate_distance_mm", "61.00", err), "setting the spacing should pass: %s", err.c_str());
  Drain d = fireShot(500.0, 58.0, 58.0, true);
  CHECK(d.shots == 1, "should be measured");
  near("61 mm -> m/s", d.last.mps, 122.0, 0.15);
  settle();
  CHECK(!storage::setValue("gate_distance_mm", "10", err), "out of range value must be rejected");
  CHECK(storage::setValue("gate_distance_mm", "60.00", err), "restore the old value");
}

static void test_gate_offset() {
  printf("[9] gate_offset_us adds to A>B and subtracts from B>A\n");
  measure::clear();
  String err;
  CHECK(storage::setValue("gate_offset_us", "2.0", err), "setting the offset should pass");
  Drain ab = fireShot(500.0, 58.0, 58.0, true);
  near("A>B dt", ab.last.dt_us, 502.0, 0.05);
  settle();
  Drain ba = fireShot(500.0, 58.0, 58.0, false);
  near("B>A dt", ba.last.dt_us, 498.0, 0.05);
  settle();
  CHECK(storage::setValue("gate_offset_us", "0", err), "restore the offset");
}

int main() {
  printf("=== Chrono host simulator (%s) ===\n", FW_VERSION);
  Serial.begin(115200);
  storage::begin();
  measure::begin();
  gates::begin();
  gates::setBlockedLevel(true);
  sim_gpio_in = 0;
  Serial.quiet = true;

  test_basic_speed();
  test_range_edges();
  test_missed_gate();
  test_noise_both_gates();
  test_shadow_suspect();
  test_burst_40_per_second();
  test_beam_blocked();
  test_gate_distance_setting();
  test_gate_offset();

  printf("\n%d checks, %d failed\n", g_checks, g_fail);
  printf(g_fail ? "SIMULATION FAILED\n" : "SIMULATION PASSED\n");
  return g_fail ? 1 : 0;
}
