#include "selftest.h"

#include "gates.h"
#include "storage.h"

namespace selftest {
namespace {

GateHealth s_h[2];
uint32_t   s_lastTick = 0;
SemaphoreHandle_t s_lock = nullptr;
uint32_t   s_lastDark = 0;
bool       s_inhibit  = false;
bool       s_ledOn    = false;
int        s_power[2] = {DEF_IR_POWER, DEF_IR_POWER};
uint32_t   s_dutyMax  = (1u << IR_PWM_BITS) - 1;
bool       s_pwmOk    = false;

void readBoth(int& c0, int& c1, uint32_t ms) {
  delay(ADC_PIPE_LAG_MS);
  gates::rxAvgBegin();
  delay(ms);
  c0 = gates::rxAvgCounts(GATE_A);
  c1 = gates::rxAvgCounts(GATE_B);
}

int settleDark(int& c0, int& c1, int lit0, int lit1, uint32_t capUs) {
  irLed(false);
  const uint32_t t0 = micros();
  int a = 0, b = 0, pa = -1, pb = -1;
  delay(ADC_PIPE_LAG_MS);
  for (;;) {
    gates::rxAvgBegin();
    delay(DARK_SETTLE_STEP_MS);
    a = gates::rxAvgCounts(GATE_A);
    b = gates::rxAvgCounts(GATE_B);
    const uint32_t el = micros() - t0;
    if (el >= capUs) break;
    const bool moved = (a - lit0) > DARK_RISE_MIN_COUNTS &&
                       (b - lit1) > DARK_RISE_MIN_COUNTS;
    if (moved && pa >= 0 &&
        (a - pa) < DARK_SETTLE_EPS_COUNTS && (b - pb) < DARK_SETTLE_EPS_COUNTS) break;
    pa = a; pb = b;
  }
  c0 = a; c1 = b;
  return (int)(micros() - t0);
}

int netSettle(int raw) {
  const int net = raw - ADC_PIPE_LAG_MS * 1000 - DARK_SETTLE_STEP_MS * 1000;
  return (net > 0) ? net : 0;
}

int ambientThresholdMv() {
  int byCeiling = ADC_CEILING_MV * 85 / 100;
  return (AMBIENT_DARK_MIN_MV < byCeiling) ? AMBIENT_DARK_MIN_MV : byCeiling;
}

void evaluate(int g) {
  GateHealth& h = s_h[g];
  h.lit_mV    = gates::countsToMv(h.lit_counts);
  h.dark_mV   = gates::countsToMv(h.dark_counts);
  h.signal_mV = h.dark_mV - h.lit_mV;
  h.range_counts = h.dark_counts - h.lit_counts;
  h.weak      = h.signal_mV < SIGNAL_WEAK_MV;
  if (h.range_counts < LIGHT_RANGE_MIN_COUNTS && h.slow) h.range_counts = 0;
  h.no_signal = h.signal_mV < (SIGNAL_WEAK_MV / 4);
  h.adjust_rl = (h.lit_mV < LIT_MV_MIN || h.lit_mV > LIT_MV_MAX);
  h.ambient   = (h.dark_mV < ambientThresholdMv());
  gates::setLightRangeCounts((uint8_t)g, h.range_counts);
}

}

void irLed(bool on) {
  if (s_pwmOk) {
    ledcWrite(PIN_IR_LED_A, on ? (s_dutyMax * (uint32_t)s_power[0]) / 100u : 0u);
    ledcWrite(PIN_IR_LED_B, on ? (s_dutyMax * (uint32_t)s_power[1]) / 100u : 0u);
  } else {
    digitalWrite(PIN_IR_LED_A, on ? HIGH : LOW);
    digitalWrite(PIN_IR_LED_B, on ? HIGH : LOW);
  }
  s_ledOn = on;
}

void irLedGate(uint8_t gate, bool on) {
  const int g = gate & 1;
  const int pin = g ? PIN_IR_LED_B : PIN_IR_LED_A;
  if (s_pwmOk) ledcWrite(pin, on ? (s_dutyMax * (uint32_t)s_power[g]) / 100u : 0u);
  else         digitalWrite(pin, on ? HIGH : LOW);
}

void irPowerGate(uint8_t g, int pct) {
  if (pct < IR_POWER_MIN) pct = IR_POWER_MIN;
  if (pct > 100) pct = 100;
  s_power[g & 1] = pct;
  if (s_ledOn) irLed(true);
}
void irPower(int pct) { irPowerGate(0, pct); irPowerGate(1, pct); }
int  irPowerNow(uint8_t g) { return s_power[g & 1]; }

bool lock(uint32_t waitMs) {
  if (!s_lock) return true;
  return xSemaphoreTake(s_lock, pdMS_TO_TICKS(waitMs)) == pdTRUE;
}
void unlock() { if (s_lock) xSemaphoreGive(s_lock); }

void begin() {
  s_lock = xSemaphoreCreateMutex();
  pinMode(PIN_IR_LED_A, OUTPUT);
  pinMode(PIN_IR_LED_B, OUTPUT);
  const bool okA = ledcAttachChannel(PIN_IR_LED_A, IR_PWM_FREQ, IR_PWM_BITS, 0);
  const bool okB = ledcAttachChannel(PIN_IR_LED_B, IR_PWM_FREQ, IR_PWM_BITS, 1);
  s_pwmOk = okA && okB;
  if (s_pwmOk) {
    const uint32_t f = ledcReadFreq(PIN_IR_LED_A);
    log_i("IR PWM: asked %u Hz %u bit, got %u Hz", IR_PWM_FREQ, IR_PWM_BITS, f);
  }
  if (!s_pwmOk) {
    if (okA) ledcDetach(PIN_IR_LED_A);
    if (okB) ledcDetach(PIN_IR_LED_B);
    pinMode(PIN_IR_LED_A, OUTPUT);
    pinMode(PIN_IR_LED_B, OUTPUT);
  }
  s_power[0] = storage::s().ir_power_a;
  s_power[1] = storage::s().ir_power_b;
  if (!gates::adcMode()) {
    analogReadResolution(12);
    (void)analogRead(PIN_RX_ANA_A);
    (void)analogRead(PIN_RX_ANA_B);
    analogSetPinAttenuation(PIN_RX_ANA_A, ADC_11db);
    analogSetPinAttenuation(PIN_RX_ANA_B, ADC_11db);
  }
  irLed(true);
}

void runFull() {
  const bool wasInhibit = s_inhibit;
  s_inhibit = true;
  if (!lock(500)) { s_inhibit = wasInhibit; return; }
  gates::pause();

  irLed(true);
  delay(5);
  readBoth(s_h[0].lit_counts, s_h[1].lit_counts, 10);

  const int settle = settleDark(s_h[0].dark_counts, s_h[1].dark_counts,
                                s_h[0].lit_counts, s_h[1].lit_counts,
                                DARK_SETTLE_CAP_FULL_US);
  irLed(true);
  for (int g = 0; g < 2; g++) {
    s_h[g].settle_us = netSettle(settle);
    s_h[g].slow      = s_h[g].settle_us > RX_SLOW_US;
  }

  evaluate(0);
  evaluate(1);
  gates::resume();
  s_lastDark = millis();
  unlock();
  s_inhibit = wasInhibit;
  s_lastTick = millis();
}

void inhibit(bool on) {
  s_inhibit = on;
  if (!on) s_lastTick = millis();
}

void tick() {
  if (s_inhibit) return;
  uint32_t now = millis();
  if ((uint32_t)(now - s_lastTick) < SELFTEST_PERIOD_MS) return;
  if (!gates::isIdle()) return;
  if (gates::gateBlockedNow(GATE_A) || gates::gateBlockedNow(GATE_B)) return;
  if (!lock(0)) return;
  s_lastTick = now;

  gates::pause();
  readBoth(s_h[0].lit_counts, s_h[1].lit_counts, 3);
  if ((uint32_t)(now - s_lastDark) >= SELFTEST_DARK_PERIOD_MS) {
    s_lastDark = now;
    int d0 = 0, d1 = 0;
    const int settle = settleDark(d0, d1, s_h[0].lit_counts, s_h[1].lit_counts,
                                  DARK_SETTLE_CAP_TICK_US);
    irLed(true);
    s_h[0].dark_counts = d0;
    s_h[1].dark_counts = d1;
    for (int g = 0; g < 2; g++) {
      s_h[g].settle_us = netSettle(settle);
      s_h[g].slow      = s_h[g].settle_us > RX_SLOW_US;
    }
    delay(ISR_REARM_DELAY_MS);
  }
  gates::resume();
  unlock();

  evaluate(0);
  evaluate(1);
}

bool calibrateAndSave(String& report) {
  const int packed = calibrateIrPower(report);
  if (!packed) return false;
  const int pa = (packed >> 8) & 0xFF, pb = packed & 0xFF;
  String err;
  if (!storage::setValue("ir_power_a", String(pa), err) ||
      !storage::setValue("ir_power_b", String(pb), err)) {
    report += "could not save: " + err + "\n";
    return false;
  }
  storage::setValue("ir_cal_done", "on", err);
  report += "saved ir_power A=" + String(pa) + "% B=" + String(pb) + "%\n";
  return true;
}

bool autoCalibrateIfNeeded() {
  if (storage::s().ir_cal_done) return false;
  Serial.println("this unit has never calibrated its IR LEDs - running a one-off sweep");
  String rep;
  const bool ok = calibrateAndSave(rep);
  Serial.print(rep);
  if (!ok) Serial.println("calibration failed - run ircal yourself later");
  return ok;
}

int calibrateIrPower(String& report) {
  if (!lock(1000)) { report = "IR LEDs are busy"; return 0; }
  gates::pause();
  report = "";
  static const int steps[] = {100, 80, 65, 55, 48, 42, 36, 31, 27, 23, 20, 17,
                              14, 12, 10, 8, 7, 6, 5, 4, 3, 2};
  const int nSteps = (int)(sizeof(steps) / sizeof(steps[0]));
  int best[2]    = {DEF_IR_POWER, DEF_IR_POWER};
  int bestErr[2] = {1 << 30, 1 << 30};
  bool done[2]   = {false, false};

  for (int i = 0; i < nSteps && !(done[0] && done[1]); i++) {
    irPower(steps[i]);
    irLed(true);
    delay(20);
    int c[2] = {0, 0};
    readBoth(c[0], c[1], 8);
    const int mv[2] = {gates::countsToMv(c[0]), gates::countsToMv(c[1])};
    report += String(steps[i]) + "%	 A " + String(mv[0]) + " mV	 B " + String(mv[1]) + " mV\n";
    for (int g = 0; g < 2; g++) {
      if (done[g]) continue;
      const int e = abs(mv[g] - LIT_MV_TARGET);
      if (e < bestErr[g]) { bestErr[g] = e; best[g] = steps[i]; }
      if (mv[g] > LIT_MV_MAX) done[g] = true;
    }
  }
  irPowerGate(0, best[0]);
  irPowerGate(1, best[1]);
  irLed(true);
  delay(50);
  gates::resume();
  unlock();
  report += "picked A " + String(best[0]) + "%  B " + String(best[1]) + "%\n";
  return (best[0] << 8) | best[1];
}

const GateHealth& health(uint8_t gate) { return s_h[gate & 1]; }

int readGateMv(uint8_t gate) { return gates::rxMv(gate); }

bool anyWarning() {
  for (int g = 0; g < 2; g++)
    if (s_h[g].weak || s_h[g].no_signal || s_h[g].ambient || s_h[g].adjust_rl) return true;
  return false;
}

String summary() {
  String out;
  for (int g = 0; g < 2; g++) {
    const GateHealth& h = s_h[g];
    out += String("gate ") + (g == 0 ? "A" : "B") +
           ": lit=" + h.lit_mV + "mV dark=" + h.dark_mV + "mV signal=" + h.signal_mV + "mV";
    if (h.no_signal) out += " [no signal]";
    else if (h.weak) out += " [weak signal]";
    if (h.adjust_rl)
      out += (h.lit_mV < LIT_MV_MIN) ? " [LED too bright, run ircal]"
                                     : " [little light reaching the receiver, check LED and beam alignment]";
    if (h.ambient)   out += " [ambient light]";
    out += String(" settle=") + h.settle_us + "us";
    if (h.slow) out += " [could not measure response time, check with trace]";
    out += "\n";
  }
  return out;
}

}
