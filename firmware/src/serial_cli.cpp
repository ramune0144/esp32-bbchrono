#include "serial_cli.h"

#include "config.h"
#include "display.h"
#include "gates.h"
#include "net.h"
#include "proto.h"
#include "qr_lite.h"
#include "selftest.h"
#include "storage.h"

namespace cli {
namespace {

String s_buf;
bool   s_jsonClient = false;
bool   s_mute       = false;

String* s_cap     = nullptr;
bool    s_capFull = false;
const size_t CAP_MAX = 6144;

void emit(const String& s) {
  if (!s_cap) { Serial.print(s); return; }
  if (s_cap->length() + s.length() <= CAP_MAX) { *s_cap += s; return; }
  if (!s_capFull) {
    s_capFull = true;
    *s_cap += "... too long for Wi-Fi - see the full output over USB\n";
  }
}

void out(const String& s) { emit(s + "\n"); }

void printStatus() {
  Settings& st = storage::s();
  out("---- chrono status ----");
  out("fw                : " FW_VERSION "  (proto " + String(PROTO_VERSION) + ")");
  out("gate_distance_mm  : " + String(st.gate_distance_mm, 2));
  out("bb_weight_g       : " + String(st.bb_weight_g, 3));
  out("gate_offset_us    : " + String(st.gate_offset_us, 2));
  out("speed_min_mps     : " + String(st.speed_min_mps, 2) +
      "  (second-gate wait " + String(gates::secondGateTimeoutUs() / 1000.0, 1) + " ms)");
  out("bb_check          : " + String(st.bb_check ? "on" : "off") +
      "  (shadow must be " + String(SHADOW_TOL_LO * 100, 0) + "-" +
      String(SHADOW_TOL_HI * 100, 0) + "% of " + String(BB_SHADOW_MM, 1) + " mm / speed)");
  out("unit_primary      : " + String(st.unit_primary));
  out("blocked_level     : " + String(st.blocked_level) +
      " (in use " + (gates::blockedLevel() ? "HIGH" : "LOW") + ")");
  out("wifi_mode         : " + String(st.wifi_mode));
  out("hostname          : " + String(st.hostname) + ".local");
  out("sta_ssid          : " + String(st.sta_ssid));
  out(net::bootSummary());
  shotmath::Stats s = measure::stats();
  out("shots " + String(s.n) + "  avg " + String(s.avg, 2) + " m/s  min " + String(s.min, 2) +
      "  max " + String(s.max, 2) + "  ES " + String(s.es, 2) + "  SD " + String(s.sd, 2) +
      "  avgJ " + String(s.avg_j, 3) + "  ROF " + String(measure::rof(), 1));
  out("rejected " + String(measure::rejectedCount()) +
      "  gate_errors " + String(gates::errorCount()) +
      "  beam " + String(gates::beamBlockedTooLong() ? "BLOCKED" : "clear"));
  emit(selftest::summary());
  out("-----------------------");
}

void printAp() {
  out("AP SSID      : " + storage::apSsid());
  out("AP PASS      : " + storage::effectiveApPass() +
      (strlen(storage::s().ap_pass) >= AP_PASS_MIN_LEN ? "  (user set)" : "  (factory)"));
  out("factory pass : " + storage::factoryPass());
  out("QR payload   : " + storage::wifiQrPayload());
}

void dumpShapes() {
  static int buf[SHADOW_BUF_SAMPLES];
  for (int g = 0; g < 2; g++) {
    int base = 0;
    double step = 0;
    uint32_t total = 0;
    const int n = gates::lastShadow((uint8_t)g, buf, SHADOW_BUF_SAMPLES, base, step, &total);
    if (n <= 0) { out(String(g == 0 ? "gate A" : "gate B") + ": no shadow captured yet"); continue; }
    int peak = base;
    for (int i = 0; i < n; i++) if (buf[i] > peak) peak = buf[i];
    const int depth = peak - base;
    out(String(g == 0 ? "gate A" : "gate B") + ": " + String(n) + " points, spaced " +
        String(step, 2) + " us  baseline " + String(gates::countsToMv(base)) +
        " mV  deepest " + String(gates::countsToMv(peak) - gates::countsToMv(base)) + " mV" +
        (((uint32_t)n < total)
           ? ("  (full shadow " + String(total) + " points = " +
              String(total * step / 1000.0, 2) + " ms, showing the start only)")
           : String("")));
    for (int i = 0; i < n; i++) {
      const int d = buf[i] - base;
      const int bars = (depth > 0) ? (d * 40 / depth) : 0;
      String bar;
      for (int k = 0; k < bars; k++) bar += '#';
      out("  " + String(i * step, 1) + "us	" + String(gates::countsToMv(buf[i])) + " mV	" + bar);
    }
  }
}

void dumpTrace(int from, int to) {
  const double step = gates::sampleStepUs();
  out("  idx\tus\tA mV\tB mV");
  int prevA = -1, prevB = -1;
  for (int i = from; i < to && i < TRACE_SAMPLES; i++) {
    const int a = gates::traceGet(GATE_A, i), b = gates::traceGet(GATE_B, i);
    const bool keep = (prevA < 0) || abs(a - prevA) > 150 || abs(b - prevB) > 150 ||
                      (i % 40) == 0;
    if (!keep) continue;
    prevA = a; prevB = b;
    out("  " + String(i) + "\t" + String((int)(i * step)) + "\t" +
        String(gates::countsToMv(a)) + "\t" + String(gates::countsToMv(b)));
  }
}

inline void waitUntil(uint32_t t0, uint32_t deadlineUs) {
  for (;;) {
    const int32_t left = (int32_t)(deadlineUs - (uint32_t)(micros() - t0));
    if (left <= 0) return;
    if (left > 2000) delay((uint32_t)(left - 1500) / 1000);
    else if (left > 1200) delay(1);
    else { while ((uint32_t)(micros() - t0) < deadlineUs) { } return; }
  }
}

void cmdIrShot(const String& rest) {
  uint32_t dt = 500, sh = 0;
  int count = 1;
  bool aFirst = true;
  int  only   = -1;
  {
    String a = rest; int field = 0;
    while (a.length()) {
      int sp = a.indexOf(' ');
      String tk = (sp < 0) ? a : a.substring(0, sp);
      a = (sp < 0) ? "" : a.substring(sp + 1);
      a.trim(); tk.trim();
      if (!tk.length()) continue;
      String low = tk; low.toLowerCase();
      if (low == "ab") { aFirst = true;  continue; }
      if (low == "ba") { aFirst = false; continue; }
      if (low == "ga") { only = 0; continue; }
      if (low == "gb") { only = 1; continue; }
      switch (field++) {
        case 0: dt = (uint32_t)tk.toInt(); break;
        case 1: sh = (uint32_t)tk.toInt(); break;
        case 2: count = tk.toInt(); break;
        default: break;
      }
    }
  }
  if (dt < 50 || dt > 400000)   { out("err: dt_us must be between 50 and 400000"); return; }
  const double shIdeal = (double)dt * 6.0 / (double)storage::s().gate_distance_mm;
  if (sh == 0) sh = (uint32_t)(shIdeal + 0.5);
  if (sh < 30) sh = 30;
  if (sh >= dt)                 { out("err: shadow_us must be smaller than dt_us"); return; }
  if (count < 1 || count > 100) { out("err: count must be between 1 and 100"); return; }
  if (!gates::adcMode())        { out("irshot works in ADC mode only"); return; }

  out("irshot: dt=" + String(dt) + "us shadow=" + String(sh) + "us n=" + String(count) +
      "  dir=" + String(only >= 0 ? (only == 0 ? "A only" : "B only")
                                  : (aFirst ? "A>B" : "B>A")) +
      "  -> expect " + String(storage::s().gate_distance_mm / (dt / 1000.0), 2) + " m/s");
  if (storage::s().bb_check && ((double)sh < shIdeal * 0.45 || (double)sh > shIdeal * 1.6))
    out("  warning: requested shadow does not match the speed (a real BB would be about " + String(shIdeal, 0) +
        " us) so bb_check will reject it - run bbcheck off to test timing only");

  selftest::inhibit(true);
  selftest::runFull();
  bool ok = selftest::lock(500);
  if (ok && (gates::lightRangeCounts(GATE_A) < LIGHT_RANGE_MIN_COUNTS ||
             gates::lightRangeCounts(GATE_B) < LIGHT_RANGE_MIN_COUNTS)) {
    out("err: light range still too small - check the LED and receiver first (run selftest)");
    ok = false;
    selftest::unlock();
  } else if (!ok) {
    out("err: IR LEDs are busy");
  }
  if (!ok) { selftest::inhibit(false); return; }

  delay(100);
  uint32_t st0[2], em0[2], dl0[2], dn0[2];
  for (int g = 0; g < 2; g++) gates::shadowStats((uint8_t)g, st0[g], em0[g], dl0[g], dn0[g]);
  for (int g = 0; g < 2; g++) out(String(g ? "  B " : "  A ") + gates::detState((uint8_t)g));
  uint32_t tA_off = 0, tA_on = 0, tB_off = 0, tB_on = 0;
  gates::traceBegin();
  delay(2);
  for (int k = 0; k < count; k++) {
    selftest::irLedGate(GATE_A, true);
    selftest::irLedGate(GATE_B, true);
    const uint8_t g1 = (only >= 0) ? (uint8_t)only : (aFirst ? GATE_A : GATE_B);
    const uint8_t g2 = aFirst ? GATE_B : GATE_A;
    const uint32_t t0 = micros();
    selftest::irLedGate(g1, false);
    const uint32_t m1 = micros();
    waitUntil(t0, sh);
    selftest::irLedGate(g1, true);
    const uint32_t m2 = micros();
    uint32_t m3 = m2, m4 = m2;
    if (only < 0) {
      waitUntil(t0, dt);
      selftest::irLedGate(g2, false);
      m3 = micros();
      waitUntil(t0, dt + sh);
      selftest::irLedGate(g2, true);
      m4 = micros();
    }
    tA_off = m1 - t0; tA_on = m2 - t0; tB_off = m3 - t0; tB_on = m4 - t0;
    if (count > 1) delay(60);
  }
  selftest::unlock();
  const uint32_t tw = millis();
  while (!gates::traceDone() && (millis() - tw) < 300) delay(2);
  delay(200);
  out("  commanded (us): A off " + String(tA_off) + " on " + String(tA_on) +
      "  B off " + String(tB_off) + " on " + String(tB_on) +
      "  -> A width " + String(tA_on - tA_off) + " B width " + String(tB_on - tB_off) +
      " dt " + String(tB_off - tA_off));
  for (int g = 0; g < 2; g++) {
    uint32_t st, em, dl, dn;
    gates::shadowStats((uint8_t)g, st, em, dl, dn);
    out(String(g == 0 ? "gate A" : "gate B") + ": shadows started " + String(st - st0[g]) +
        " passed on " + String(em - em0[g]) + " dropped too long " + String(dl - dl0[g]) +
        " dropped too narrow " + String(dn - dn0[g]));
  }
  for (int g = 0; g < 2; g++) out(String(g ? "  B " : "  A ") + gates::detState((uint8_t)g));
  dumpShapes();
  dumpTrace(0, TRACE_SAMPLES);
  selftest::inhibit(false);
}

void cmdPulse(const String& rest) {
  static uint32_t genDt[64];

  double dt_us  = 500.0;
  int    count  = 1;
  double rate   = 40.0;
  bool   aFirst = true;
  double shadow = 50.0;
  double rise   = 0.0;

  String a = rest;
  int field = 0;
  while (a.length()) {
    int sp = a.indexOf(' ');
    String tk = (sp < 0) ? a : a.substring(0, sp);
    a = (sp < 0) ? "" : a.substring(sp + 1);
    a.trim();
    tk.trim();
    if (!tk.length()) continue;
    String low = tk; low.toLowerCase();
    if (low == "ab") { aFirst = true;  continue; }
    if (low == "ba") { aFirst = false; continue; }
    switch (field++) {
      case 0: dt_us  = tk.toFloat(); break;
      case 1: count  = tk.toInt();   break;
      case 2: rate   = tk.toFloat(); break;
      case 3: shadow = tk.toFloat(); break;
      case 4: rise   = tk.toFloat(); break;
      default: break;
    }
  }
  if (dt_us < 1.0 || dt_us > 50000.0) { out("err: dt_us must be between 1 and 50000"); return; }
  if (count < 1 || count > 2000)      { out("err: count must be between 1 and 2000"); return; }
  if (shadow < 1.0 || shadow > dt_us) { out("err: shadow_us must be >= 1 and no more than dt_us"); return; }

  if (gates::gateBlockedNow(GATE_A) || gates::gateBlockedNow(GATE_B)) {
    out("err: a gate is blocked - clear the beam first");
    return;
  }

  const bool adc = gates::adcMode();
  selftest::inhibit(true);
  if (!adc) {
    selftest::irLed(false);
    delay(5);
    const bool freeA = gates::pinLevel(GATE_A);
    const bool freeB = gates::pinLevel(GATE_B);
    if (!freeA || !freeB) {
      selftest::irLed(true);
      selftest::inhibit(false);
      out("err: IR LEDs are off but the pins are still driven LOW (A=" + String(freeA ? "H" : "L") +
          " B=" + String(freeB ? "H" : "L") + ") - not driving them, to protect the circuit");
      return;
    }
  }

  out("pulse: dt=" + String(dt_us, 2) + "us  n=" + String(count) +
      "  rate=" + String(rate, 1) + "/s  dir=" + String(aFirst ? "A>B" : "B>A") +
      "  shadow=" + String(shadow, 1) + "us  rise=" +
      String(rise > 0 ? rise : 10.0, 1) + "us");

  const bool quiet = s_mute;
  s_mute = true;

  const UBaseType_t prio0 = uxTaskPriorityGet(nullptr);
  vTaskPrioritySet(nullptr, 4);

  gates::injectBegin();
  delay(250);

  const uint32_t shots0 = measure::totalShots();
  const uint32_t rej0   = measure::rejectedCount();
  const uint32_t err0   = gates::errorCount();
  const uint32_t isrA0  = gates::isrCount(GATE_A);
  const uint32_t isrB0  = gates::isrCount(GATE_B);

  const uint32_t t0 = millis();
  const int made = gates::injectRun(aFirst, dt_us, shadow, count, rate,
                                    genDt, (int)(sizeof(genDt) / sizeof(genDt[0])),
                                    rise);
  const uint32_t span = millis() - t0;
  delay(300);

  const uint32_t isrA = gates::isrCount(GATE_A) - isrA0;
  const uint32_t isrB = gates::isrCount(GATE_B) - isrB0;

  gates::injectEnd();
  vTaskPrioritySet(nullptr, prio0);
  s_mute = quiet;
  if (!adc) selftest::irLed(true);
  delay(IR_SETTLE_MS);
  selftest::inhibit(false);

  const uint32_t got = measure::totalShots() - shots0;
  const uint32_t rej = measure::rejectedCount() - rej0;
  const uint32_t ger = gates::errorCount() - err0;
  const double   cpu = gates::cyclesPerUs();

  out("  generated " + String(made) + " shots in " + String(span) + " ms  ->  recorded " +
      String(got) + "  reject " + String(rej) + "  gate_errors " + String(ger));

  const int n    = measure::count();
  const int base = n - (int)got;
  const int cmp  = (base < 0) ? 0 : (int)min((uint32_t)min(made, 64), got);
  if (cmp > 0) {
    double worst = 0, worstPpm = 0, sumMps = 0, minMps = 1e9, maxMps = 0;
    for (int i = 0; i < cmp; i++) {
      int hi = base + i;
      if (hi < 0 || hi >= n) continue;
      const Shot& sh = measure::at(hi);
      const double gen = genDt[i] / cpu;
      const double e   = sh.dt_us - gen;
      if (fabs(e) > fabs(worst)) { worst = e; worstPpm = gen > 0 ? e / gen * 1e6 : 0; }
      sumMps += sh.mps;
      if (sh.mps < minMps) minMps = sh.mps;
      if (sh.mps > maxMps) maxMps = sh.mps;
    }
    out("  real generated dt " + String(genDt[0] / cpu, 3) + " us (first shot)  " +
        "worst error " + String(worst, 3) + " us (" + String(worstPpm, 0) + " ppm)");
    out("  speed avg " + String(sumMps / cmp, 2) + " m/s  min " + String(minMps, 2) +
        "  max " + String(maxMps, 2) + " (from the first " + String(cmp) + " shots)");
  }
  {
    shotmath::Stats st = measure::stats();
    out("  whole set: avg " + String(st.avg, 2) + " m/s  min " + String(st.min, 2) +
        "  max " + String(st.max, 2) + "  ES " + String(st.es, 2) +
        "  SD " + String(st.sd, 3) + "  ROF " + String(measure::rof(), 1));
  }
  out("  worst shot timing lag " + String(gates::injectMaxLateUs() / 1000.0, 2) + " ms");
  out("  ISR edges during the test: A=" + String(isrA) + " B=" + String(isrB) +
      "  (both should be " + String(made * 2) + ")");
}

void handleText(const String& raw) {
  String line = raw;
  line.trim();
  if (line.length() == 0) return;

  int sp = line.indexOf(' ');
  String cmd = (sp < 0) ? line : line.substring(0, sp);
  String rest = (sp < 0) ? "" : line.substring(sp + 1);
  rest.trim();
  cmd.toLowerCase();

  String err;
  if (cmd == "help" || cmd == "?") { printHelp(); return; }
  if (cmd == "status") { printStatus(); return; }
  if (cmd == "ip") { out(net::bootSummary()); return; }
  if (cmd == "vmin") {
    if (!rest.length()) {
      out("speed_min_mps = " + String(storage::s().speed_min_mps, 2) +
          " m/s  -> second-gate wait " + String(gates::secondGateTimeoutUs() / 1000.0, 1) + " ms");
      return;
    }
    String err;
    if (!storage::setValue("speed_min_mps", rest, err)) { out("error: " + err); return; }
    out("speed_min_mps = " + String(storage::s().speed_min_mps, 2) +
        " m/s  -> second-gate wait " + String(gates::secondGateTimeoutUs() / 1000.0, 1) + " ms");
    return;
  }
  if (cmd == "bbcheck") {
    if (rest.length()) {
      String err;
      if (!storage::setValue("bb_check", rest, err)) { out("error: " + err); return; }
    }
    out("bb_check = " + String(storage::s().bb_check ? "on" : "off"));
    return;
  }
  if (cmd == "disp") {
    String a = rest;
    a.trim();
    int sp = a.indexOf(' ');
    String key = (sp < 0) ? a : a.substring(0, sp);
    String val = (sp < 0) ? "" : a.substring(sp + 1);
    key.toLowerCase();
    val.trim();
    if (key.length() == 0) { out(display::info()); return; }
    if (key == "next") { display::nextScreen(); out(display::info()); return; }
    String err;
    if (key == "on" || key == "off") {
      if (!storage::setValue("disp_on", key, err)) { out("error: " + err); return; }
      display::setEnabled(key == "on");
      out(display::info());
      return;
    }
    if (key == "rot" || key == "sh1106") {
      const String skey = (key == "rot") ? "disp_rot" : "disp_sh1106";
      if (val.length() == 0) { out(skey + " = " + storage::getValue(skey)); return; }
      if (!storage::setValue(skey, val, err)) { out("error: " + err); return; }
      out(skey + " = " + storage::getValue(skey) + " (takes effect after reboot)");
      return;
    }
    out("usage: disp [on|off|next|rot on/off|sh1106 on/off]");
    return;
  }
  if (cmd == "clear") { measure::clear(); out("session cleared"); return; }
  if (cmd == "selftest") { selftest::runFull(); emit(selftest::summary()); return; }
  if (cmd == "pulse") { cmdPulse(rest); return; }
  if (cmd == "ir") {
    String v = rest; v.toLowerCase();
    if (v == "off") {
      selftest::inhibit(true);
      selftest::irLed(false);
      out("IR LEDs: held off  (run `ir on` to turn them back on)");
    } else {
      selftest::irLed(true);
      selftest::inhibit(false);
      out("IR LEDs: on (self-test works normally)");
    }
    delay(50);
    out("  A " + String(selftest::readGateMv(GATE_A)) + " mV (" +
        String(gates::pinLevel(GATE_A) ? "H" : "L") + ")   B " +
        String(selftest::readGateMv(GATE_B)) + " mV (" +
        String(gates::pinLevel(GATE_B) ? "H" : "L") + ")");
    return;
  }
  if (cmd == "mv") {
    uint32_t secs = rest.length() ? (uint32_t)rest.toInt() : 15;
    if (secs < 1 || secs > 120) secs = 15;
    out("mv " + String(secs) + " s  (the ADC at 12 dB reads up to about " +
        String(ADC_CEILING_MV) + " mV, a pinned value means higher than that)");
    for (int g = 0; g < 2; g++) {
      const int base = gates::baselineCounts((uint8_t)g);
      out(String(g == 0 ? "  gate A" : "  gate B") + " baseline " +
          String(gates::countsToMv(base)) + " mV  shadow threshold at " +
          String(gates::countsToMv(base + gates::thresholdCounts((uint8_t)g))) + " mV");
    }
    int loA = 9999, hiA = 0, loB = 9999, hiB = 0;
    const uint32_t t0 = millis();
    while ((uint32_t)(millis() - t0) < secs * 1000UL) {
      const int a = selftest::readGateMv(GATE_A);
      const int b = selftest::readGateMv(GATE_B);
      if (a < loA) loA = a;
      if (a > hiA) hiA = a;
      if (b < loB) loB = b;
      if (b > hiB) hiB = b;
      out("  A " + String(a) + " mV (" + String(gates::gateBlockedNow(GATE_A) ? "blocked" : "clear") +
          ")   B " + String(b) + " mV (" + String(gates::gateBlockedNow(GATE_B) ? "blocked" : "clear") + ")");
      delay(150);
    }
    out("range seen: A " + String(loA) + "-" + String(hiA) + " mV (swing " + String(hiA - loA) +
        ")   B " + String(loB) + "-" + String(hiB) + " mV (swing " + String(hiB - loB) + ")");
    return;
  }
  if (cmd == "watch") {
    uint32_t secs = rest.length() ? (uint32_t)rest.toInt() : 15;
    if (secs < 1 || secs > 120) secs = 15;
    const uint32_t a0 = gates::isrCount(GATE_A), b0 = gates::isrCount(GATE_B);
    const uint32_t e0 = gates::errorCount(), s0 = measure::totalShots();
    uint32_t la = a0, lb = b0;
    out("watch " + String(secs) + " s - go ahead and shoot (every edge the ISR sees shows up here)");
    const uint32_t t0 = millis();
    while ((uint32_t)(millis() - t0) < secs * 1000UL) {
      const uint32_t a = gates::isrCount(GATE_A), b = gates::isrCount(GATE_B);
      if (a != la || b != lb) {
        out("  t=" + String(millis() - t0) + "ms  A +" + String(a - la) +
            " (total " + String(a - a0) + ")   B +" + String(b - lb) +
            " (total " + String(b - b0) + ")   pins now A=" +
            String(gates::pinLevel(GATE_A) ? "H" : "L") + " B=" +
            String(gates::pinLevel(GATE_B) ? "H" : "L"));
        la = a; lb = b;
      }
      delay(5);
    }
    out("summary: edges A=" + String(gates::isrCount(GATE_A) - a0) +
        "  B=" + String(gates::isrCount(GATE_B) - b0) +
        "  shots recorded=" + String(measure::totalShots() - s0) +
        "  gate_errors=" + String(gates::errorCount() - e0));
    out("reading: 2 edges per gate per shot = normal | no edges = voltage never crosses the logic threshold");
    out("         one gate only = the other is not sensitive enough | far too many edges = a noisy signal");
    return;
  }
  if (cmd == "clk") {
    for (int mode = 0; mode < 2; mode++) {
      const int64_t  u0 = esp_timer_get_time();
      const uint32_t c0 = esp_cpu_get_cycle_count();
      if (mode == 0) {
        while (esp_timer_get_time() - u0 < 300000) {  }
      } else {
        while (esp_timer_get_time() - u0 < 300000) vTaskDelay(1);
      }
      const uint32_t dc = esp_cpu_get_cycle_count() - c0;
      const int64_t  du = esp_timer_get_time() - u0;
      out(String(mode == 0 ? "busy " : "idle ") + "real time " + String((long)du) +
          " us  cycle " + String((unsigned long)dc) + "  -> " +
          String(dc / (double)du, 2) + " cycle/us (should be " +
          String(getCpuFrequencyMhz()) + ")");
    }
    return;
  }
  if (cmd == "pins") {
    if (gates::adcMode()) {
      out("receiver mode: ADC continuous - receivers wired straight to GPIO" +
          String(PIN_RX_DIG_A) + "/GPIO" + String(PIN_RX_DIG_B));
      out("sample rate (from " + String(gates::rateWindows()) + " clean windows): " +
          String(gates::sampleRateHz(), 1) +
          " sample/s total = " + String(gates::sampleStepUs(), 3) + " us per sample per gate");
      out("stream: DMA overflows " + String(gates::dmaOverflowCount()) + "  restarts " +
          String(gates::adcRestarts()) + "  shadow detector " +
          String(gates::isPaused() ? "paused" : "running"));
      out("event queue: dropped " + String(gates::queueDrops()) +
          "  (shots thrown away because the measure task could not keep up)");
      for (int g = 0; g < 2; g++) {
        const int base = gates::baselineCounts((uint8_t)g);
        const int thr  = gates::thresholdCounts((uint8_t)g);
        const int rng  = gates::lightRangeCounts((uint8_t)g);
        out(String(g == 0 ? "gate A" : "gate B") +
            ": now " + String(gates::rxMv((uint8_t)g)) + " mV" +
            "  baseline " + String(gates::countsToMv(base)) + " mV" +
            "  threshold +" + String(gates::countsToMv(base + thr) - gates::countsToMv(base)) + " mV" +
            "  light range " + String(gates::countsToMv(base + rng) - gates::countsToMv(base)) + " mV");
        out("        counts: last=" + String(gates::rxAvgCounts((uint8_t)g)) +
            " base=" + String(base) + " thr=" + String(thr) + " range=" + String(rng) +
            "  (selftest lit=" + String(selftest::health((uint8_t)g).lit_counts) +
            " dark=" + String(selftest::health((uint8_t)g).dark_counts) + ")");
        uint32_t st = 0, em = 0, dl = 0, dn = 0;
        gates::shadowStats((uint8_t)g, st, em, dl, dn);
        out("        shadows: started " + String(st) + " passed on " + String(em) +
            " dropped too long " + String(dl) + " dropped too narrow " + String(dn));
        out("        noise " + String(gates::noiseCounts((uint8_t)g)) + " counts" +
            "  shadows detected " + String(gates::isrCount((uint8_t)g)) +
            "  state " + String(gates::gateBlockedNow((uint8_t)g) ? "BLOCKED" : "clear"));
      }
      if (gates::lightRangeCounts(GATE_A) < LIGHT_RANGE_MIN_COUNTS ||
          gates::lightRangeCounts(GATE_B) < LIGHT_RANGE_MIN_COUNTS)
        out("! light range too small, shadow detection not started - run selftest and check lit/dark");
      return;
    }
    out("GPIO" + String(PIN_RX_DIG_A) + " (gate A) = " + String(gates::pinLevel(GATE_A) ? "HIGH" : "LOW") +
        "   GPIO" + String(PIN_RX_DIG_B) + " (gate B) = " + String(gates::pinLevel(GATE_B) ? "HIGH" : "LOW"));
    out("blocked_level = " + String(gates::blockedLevel() ? "HIGH" : "LOW") +
        " -> A " + String(gates::gateBlockedNow(GATE_A) ? "BLOCKED" : "clear") +
        ", B " + String(gates::gateBlockedNow(GATE_B) ? "BLOCKED" : "clear"));
    out("ISR edges: A=" + String(gates::isrCount(GATE_A)) + " B=" + String(gates::isrCount(GATE_B)));
    out("event queue: dropped " + String(gates::queueDrops()));
    for (int g = 0; g < 2; g++) {
      bool up = false, dn = false;
      gates::probePulls((uint8_t)g, up, dn);
      const char* verdict = (up && !dn) ? "floating (nothing connected)"
                          : (!up && !dn) ? "driven LOW from outside"
                          : (up && dn)   ? "driven HIGH from outside"
                                         : "odd: follows the pull the wrong way";
      out(String(g == 0 ? "gate A" : "gate B") + " pull-up=" + String(up ? "H" : "L") +
          " pull-down=" + String(dn ? "H" : "L") + " -> " + verdict);
    }
    return;
  }

  if (cmd == "ircal") {
    String rep;
    const bool ok = selftest::calibrateAndSave(rep);
    emit(rep);
    if (!ok) { out("cancelled / could not save"); return; }
    selftest::runFull();
    emit(selftest::summary());
    return;
  }
  if (cmd == "irpow") {
    if (rest.length()) {
      const int sp = rest.indexOf(' ');
      const String va = (sp < 0) ? rest : rest.substring(0, sp);
      const String vb = (sp < 0) ? rest : rest.substring(sp + 1);
      String err;
      if (!storage::setValue("ir_power_a", va, err) ||
          !storage::setValue("ir_power_b", vb, err)) { out("error: " + err); return; }
      selftest::irPowerGate(GATE_A, va.toInt());
      selftest::irPowerGate(GATE_B, vb.toInt());
      selftest::irLed(true);
      delay(50);
      selftest::runFull();
      emit(selftest::summary());
    } else {
      out("ir_power: A " + String(selftest::irPowerNow(GATE_A)) + "%  B " +
          String(selftest::irPowerNow(GATE_B)) + "%");
    }
    return;
  }
  if (cmd == "trace") {
    if (!gates::adcMode()) { out("trace works in ADC mode only"); return; }
    uint32_t offMs = rest.length() ? (uint32_t)rest.toInt() : 4;
    if (offMs < 1 || offMs > 8) offMs = 4;
    selftest::inhibit(true);
    if (!selftest::lock(500)) { selftest::inhibit(false); out("err: IR LEDs are busy"); return; }
    selftest::irLed(true);
    delay(50);
    gates::traceBegin();
    delay(2);
    const int mOff = gates::tracePos();
    selftest::irLed(false);
    delay(offMs);
    const int mOn = gates::tracePos();
    selftest::irLed(true);
    uint32_t t0 = millis();
    while (!gates::traceDone() && (millis() - t0) < 200) delay(2);
    selftest::unlock();
    selftest::inhibit(false);
    const double step = gates::sampleStepUs();
    out("trace: LEDs off at point " + String(mOff) + " back on at point " + String(mOn) +
        "  (" + String(step, 2) + " us per point, samples lag the command by the DMA pipe)");
    out("  idx	us	A mV	B mV");
    int prevA = -1, prevB = -1;
    for (int i = 0; i < TRACE_SAMPLES; i++) {
      const int a = gates::traceGet(GATE_A, i), b = gates::traceGet(GATE_B, i);
      const bool keep = (prevA < 0) || abs(a - prevA) > 40 || abs(b - prevB) > 40 ||
                        (i % 32) == 0;
      if (!keep) continue;
      prevA = a; prevB = b;
      out("  " + String(i) + "	" + String((int)(i * step)) + "	" +
          String(gates::countsToMv(a)) + "	" + String(gates::countsToMv(b)));
    }
    return;
  }
  if (cmd == "rxtime") {
    selftest::inhibit(true);
    if (!selftest::lock(500)) { selftest::inhibit(false); out("err: IR LEDs are busy"); return; }
    gates::pause();
    selftest::irLed(true);
    delay(100);
    gates::rxAvgBegin();
    delay(5);
    const int litA = gates::rxAvgCounts(GATE_A), litB = gates::rxAvgCounts(GATE_B);
    out("lit: A " + String(litA) + " B " + String(litB) + " counts (" +
        String(gates::countsToMv(litA)) + " / " + String(gates::countsToMv(litB)) + " mV)");

    out("-- LEDs off (same as a BB blocking the beam) --");
    selftest::irLed(false);
    uint32_t t0 = micros();
    for (int i = 0; i < 24; i++) {
      gates::rxAvgBegin();
      delay(1);
      const int a = gates::rxAvgCounts(GATE_A), b = gates::rxAvgCounts(GATE_B);
      const uint32_t el = micros() - t0;
      out("  " + String(el) + "us	A " + String(a) + "	B " + String(b));
      if (el > 20000) break;
      if (i >= 8) delay(1 << (i - 8));
    }
    out("-- LEDs back on --");
    selftest::irLed(true);
    t0 = micros();
    for (int i = 0; i < 16; i++) {
      gates::rxAvgBegin();
      delay(1);
      const int a = gates::rxAvgCounts(GATE_A), b = gates::rxAvgCounts(GATE_B);
      const uint32_t el = micros() - t0;
      out("  " + String(el) + "us	A " + String(a) + "	B " + String(b));
      if (el > 20000) break;
      if (i >= 6) delay(1 << (i - 6));
    }
    gates::resume();
    selftest::unlock();
    selftest::inhibit(false);
    return;
  }
  if (cmd == "scope") {
    if (!gates::adcMode()) { out("scope works in ADC mode only"); return; }
    dumpShapes();
    return;
  }
  if (cmd == "irshot") { cmdIrShot(rest); return; }

  if (cmd == "dist") {
    if (!storage::setValue("gate_distance_mm", rest, err)) { out("error: " + err); return; }
    out("gate_distance_mm = " + String(storage::s().gate_distance_mm, 2));
    return;
  }
  if (cmd == "bb") {
    if (!storage::setValue("bb_weight_g", rest, err)) { out("error: " + err); return; }
    out("bb_weight_g = " + String(storage::s().bb_weight_g, 3));
    return;
  }
  if (cmd == "offset") {
    if (!storage::setValue("gate_offset_us", rest, err)) { out("error: " + err); return; }
    out("gate_offset_us = " + String(storage::s().gate_offset_us, 2));
    return;
  }
  if (cmd == "unit") {
    if (!storage::setValue("unit_primary", rest, err)) { out("error: " + err); return; }
    out("unit_primary = " + String(storage::s().unit_primary));
    return;
  }
  if (cmd == "level") {
    if (!storage::setValue("blocked_level", rest, err)) { out("error: " + err); return; }
    String bl = storage::s().blocked_level;
    if (bl == "HIGH") gates::setBlockedLevel(true);
    else if (bl == "LOW") gates::setBlockedLevel(false);
    else gates::autoDetectBlockedLevel();
    out("blocked_level = " + bl + " (in use " + (gates::blockedLevel() ? "HIGH" : "LOW") + ")");
    return;
  }
  if (cmd == "hostname") {
    if (!storage::setValue("hostname", rest, err)) { out("error: " + err); return; }
    out("hostname = " + String(storage::s().hostname) + ".local (reboot for full effect)");
    return;
  }
  if (cmd == "mode") {
    if (!storage::setValue("wifi_mode", rest, err)) { out("error: " + err); return; }
    net::applyMode();
    out("wifi_mode = " + String(storage::s().wifi_mode));
    return;
  }
  if (cmd == "wifi") {
    if (rest == "forget") { net::forgetSta(); out("Wi-Fi forgotten, AP is up"); return; }
    int sp2 = rest.indexOf(' ');
    String ssid = (sp2 < 0) ? rest : rest.substring(0, sp2);
    String pass = (sp2 < 0) ? "" : rest.substring(sp2 + 1);
    if (ssid.length() == 0) { out("usage: wifi <ssid> <password>  or  wifi forget"); return; }
    net::setStaCreds(ssid, pass);
    out("Wi-Fi saved, connecting to " + ssid + " ...");
    return;
  }
  if (cmd == "ap") {
    if (rest.length() == 0) { printAp(); return; }
    if (rest == "qr") { printQr(storage::wifiQrPayload()); return; }
    if (rest.startsWith("pass")) {
      String np = rest.substring(4);
      np.trim();
      if (np.length() == 0) { out("usage: ap pass <new password>  or  ap pass factory"); return; }
      if (np == "factory") np = "";
      if (!storage::setApPass(np, err)) { out("error: " + err); return; }
      out("new AP password set: " + storage::effectiveApPass() + " (applies next time the AP starts)");
      return;
    }
    out("usage: ap | ap pass <new> | ap pass factory | ap qr");
    return;
  }
  if (cmd == "label") {
    out(storage::apSsid() + "," + storage::effectiveApPass() + "," +
        storage::macString() + "," + FW_VERSION);
    return;
  }
  if (cmd == "factory") {
    if (rest == "regen CONFIRM") {
      out("new factory password: " + storage::regenFactoryPass());
    } else {
      out("usage: factory regen CONFIRM  (for QC before the sticker goes on, nothing else)");
    }
    return;
  }
  if (cmd == "reset") {
    out("clearing every setting (factory password untouched) and rebooting ...");
    storage::factoryReset();
    Serial.flush();
    delay(200);
    ESP.restart();
    return;
  }
  if (cmd == "reboot") {
    out("rebooting ...");
    Serial.flush();
    delay(200);
    ESP.restart();
    return;
  }

  out("unknown command '" + cmd + "' - type help");
}

}

void runLine(const String& line, String& buf) {
  buf = "";
  s_cap = &buf;
  s_capFull = false;
  handleText(line);
  s_cap = nullptr;
}

void begin() {
  s_buf.reserve(160);
}

bool jsonClientAttached() { return s_jsonClient; }

void printHelp() {
  out("commands:");
  out("  dist <mm>              gate spacing (20-150)");
  out("  bb <g>                 BB weight");
  out("  offset <us>            compensate the two gates (+ = A>B)");
  out("  unit fps|mps           primary unit");
  out("  level auto|HIGH|LOW    signal polarity that counts as blocked");
  out("  vmin [m/s]             lowest accepted speed (set it low to catch slow objects)");
  out("  bbcheck [on|off]       check the shadow length fits the speed (rejects fingers, pencils, debris)");
  out("  disp [on|off|next]     OLED: on / off / next page (bare disp = status)");
  out("  disp rot|sh1106 on|off rotate 180 / select the SH1106 chip");
  out("  clear                  clear the session");
  out("  status                 settings + stats + self-test");
  out("  selftest               check LEDs and receivers now");
  out("  wifi <ssid> <pass>     set Wi-Fi");
  out("  wifi forget            forget Wi-Fi");
  out("  mode auto|ap_only|off  Wi-Fi mode");
  out("  hostname <name>        mDNS name (<name>.local)");
  out("  ip                     mode / IP / URL");
  out("  ap                     SSID + AP password + factory password");
  out("  ap pass <new>          set the AP password (8-63 chars)");
  out("  ap pass factory        go back to the factory password");
  out("  ap qr                  Wi-Fi QR code (scan and connect)");
  out("  label                  one line for the sticker");
  out("  reset                  factory reset (factory password untouched)");
  out("  reboot                 restart");
  out("  pins                   raw gate pin levels (wiring debug)");
  out("  watch [seconds]        live signal edges while shooting (find dropped shots)");
  out("  mv [seconds]           live receiver voltage at the gate pins");
  out("  rxtime                 rough receiver response time (use trace for detail)");
  out("  ir on|off              hold the IR LEDs on or off (check them with a phone camera)");
  out("  scope                  print the last shadow of each gate (ADC mode)");
  out("  trace [ms]             scope: turn the LEDs off and print the raw waveform");
  out("  irshot [dt] [sh] [n] [ab|ba|ga|gb]");
  out("                         fake shot by blinking the IR LEDs (tests the whole chain)");
  out("  ircal                  sweep for the IR power the receiver answers fast enough");
  out("  irpow [%A] [%B]        read or set IR power per gate (2-100%)");
  out("  pulse [dt] [n] [hz] [ab|ba] [shadow] [rise]");
  out("                         inject a fake signal into the gate pins");
  out("                         ADC mode feeds simulated samples, wiring can stay connected");
  out("  help                   this text");
  out("a line starting with { is a JSON command from the Web Serial page");
}

void printBanner() {
  out("");
  out("=== Airsoft Chronograph " FW_VERSION " ===");
  out("AP SSID: " + storage::apSsid() + "  PASS: " + storage::effectiveApPass());
  out(net::bootSummary());
  printStatus();
  out(proto::csvHeader());
  out("type help for the command list");
}

void printQr(const String& payload) {
  static qrlite::Qr q;
  if (!qrlite::encode(payload.c_str(), q)) { out("QR: payload too long"); return; }
  const int quiet = 4;
  const int n = q.size + quiet * 2;
  out("");
  out("scan this QR with a phone to join the chrono Wi-Fi:");
  for (int y = 0; y < n; y += 2) {
    String line;
    for (int x = 0; x < n; x++) {
      bool top = q.get(x - quiet, y - quiet);
      bool bot = q.get(x - quiet, y + 1 - quiet);
      if (top && bot) line += " ";
      else if (top)   line += "▄";
      else if (bot)   line += "▀";
      else            line += "█";
    }
    out(line);
  }
  out("");
  out(payload);
}

void onShot(const Shot& s) {
  if (s_mute) return;
  if (!s_jsonClient) out(proto::csvLine(s));
  out(proto::shotJson(s));
}

void poll() {
  while (Serial.available()) {
    char c = (char)Serial.read();
    if (c == '\r') continue;
    if (c == '\n') {
      String line = s_buf;
      s_buf = "";
      line.trim();
      if (line.startsWith("{")) {
        if (line.indexOf("\"hello\"") >= 0) s_jsonClient = true;
        String reply = proto::handleCommand(line, proto::SRC_SERIAL);
        int start = 0;
        while (start < (int)reply.length()) {
          int nl = reply.indexOf('\n', start);
          if (nl < 0) nl = reply.length();
          if (nl > start) out(reply.substring(start, nl));
          start = nl + 1;
        }
      } else if (line.length()) {
        handleText(line);
      }
      continue;
    }
    if (s_buf.length() < 512) s_buf += c;
  }
}

}
