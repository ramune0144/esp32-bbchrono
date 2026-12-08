#include "display.h"

#include <Wire.h>

#include "gates.h"
#include "net.h"
#include "oled_gfx.h"
#include "selftest.h"
#include "storage.h"

namespace display {
namespace {

oled::Canvas s_cv;
uint8_t s_sent[oled::W * oled::PAGES];
bool s_have = false;
uint8_t s_addr = 0;
int s_colOffset = 0;
bool s_on = true;

enum Screen : uint8_t { SC_SHOT = 0, SC_STATS, SC_INFO, SC_COUNT };
volatile uint8_t s_screen = SC_SHOT;
volatile bool s_redraw = true;

volatile bool s_haveShot = false;
Shot s_shot;
portMUX_TYPE s_mux = portMUX_INITIALIZER_UNLOCKED;

char s_note[22] = {0};
uint32_t s_noteMs = 0;

bool s_btnPrev = true;
uint32_t s_btnMs = 0;

bool cmd(uint8_t c) {
  Wire.beginTransmission(s_addr);
  Wire.write((uint8_t)0x00);
  Wire.write(c);
  return Wire.endTransmission() == 0;
}

bool cmd2(uint8_t c, uint8_t v) { return cmd(c) && cmd(v); }

bool probe(uint8_t addr) {
  Wire.beginTransmission(addr);
  return Wire.endTransmission() == 0;
}

void initPanel() {
  const bool rot = storage::s().disp_rot;
  cmd(0xAE);
  cmd2(0x20, 0x02);
  cmd2(0xA8, 0x3F);
  cmd2(0xD3, 0x00);
  cmd(0x40);
  cmd2(0x81, 0xCF);
  cmd(rot ? 0xA0 : 0xA1);
  cmd(rot ? 0xC0 : 0xC8);
  cmd2(0xDA, 0x12);
  cmd2(0xD5, 0x80);
  cmd2(0xD9, 0xF1);
  cmd2(0xDB, 0x40);
  cmd(0xA4);
  cmd(0xA6);
  if (!storage::s().disp_sh1106) {
    cmd2(0x8D, 0x14);
  } else {
    cmd2(0xAD, 0x8B);
  }
  cmd(0xAF);
}

void flushPage(int page) {
  const uint8_t col = (uint8_t)s_colOffset;
  cmd((uint8_t)(0xB0 | page));
  cmd((uint8_t)(0x00 | (col & 0x0F)));
  cmd((uint8_t)(0x10 | (col >> 4)));
  const uint8_t* p = &s_cv.buf[page * oled::W];
  for (int i = 0; i < oled::W; i += 32) {
    Wire.beginTransmission(s_addr);
    Wire.write((uint8_t)0x40);
    Wire.write(p + i, 32);
    Wire.endTransmission();
  }
}

int flushChanged() {
  int n = 0;
  for (int pg = 0; pg < oled::PAGES; pg++) {
    const int off = pg * oled::W;
    if (memcmp(&s_cv.buf[off], &s_sent[off], oled::W) == 0) continue;
    flushPage(pg);
    memcpy(&s_sent[off], &s_cv.buf[off], oled::W);
    n++;
    vTaskDelay(1);
  }
  return n;
}

void num(char* out, size_t cap, double v, int dec) {
  snprintf(out, cap, "%.*f", dec, v);
}

void bigValue(int y, const char* value, const char* unit) {
  const int uw = unit && unit[0] ? oled::Canvas::textWidth(unit, 1) + 3 : 0;
  int scale = 4;
  while (scale > 1 &&
         oled::Canvas::textWidth(value, scale) + uw > oled::W) {
    scale--;
  }
  const int vw = oled::Canvas::textWidth(value, scale);
  const int x = (oled::W - vw - uw) / 2;
  s_cv.text(x < 0 ? 0 : x, y, value, scale);
  if (uw) {
    s_cv.text(x + vw + 3, y + oled::Canvas::textHeight(scale) - 7, unit, 1);
  }
}

void header(const char* left, const char* right, const char* mid = nullptr) {
  s_cv.text(0, 0, left, 1);
  if (mid && mid[0]) s_cv.textCenter(0, oled::W - 1, 0, mid, 1);
  if (right && right[0]) s_cv.textRight(oled::W - 1, 0, right, 1);
  s_cv.hline(8);
}

void rofText(char* out, size_t cap, bool withLabel) {
  const double r = measure::rof();
  if (r <= 0.0) {
    if (withLabel) snprintf(out, cap, "ROF --");
    else if (cap) out[0] = 0;
    return;
  }
  if (withLabel) snprintf(out, cap, "ROF %.1f/S", r);
  else           snprintf(out, cap, "%.0f/S", r);
}

void footerNote() {
  if (!s_note[0]) return;
  if (millis() - s_noteMs > 4000) { s_note[0] = 0; return; }
  s_cv.fill(0, 55, oled::W, 9, false);
  s_cv.hline(54);
  s_cv.text(0, 56, s_note, 1);
}

void drawShot() {
  char buf[24], l[20], r[20];
  if (!s_haveShot) {
    header("CHRONO", FW_VERSION);
    s_cv.textCenter(0, oled::W - 1, 22, "READY", 3);
    s_cv.textCenter(0, oled::W - 1, 46, "WAITING FOR SHOT", 1);
    return;
  }
  Shot sh;
  portENTER_CRITICAL(&s_mux);
  sh = s_shot;
  portEXIT_CRITICAL(&s_mux);

  snprintf(l, sizeof(l), "SHOT %lu", (unsigned long)sh.idx);
  snprintf(r, sizeof(r), "%s%s", sh.dirAtoB ? "A>B" : "B>A", sh.suspect ? " ?" : "");
  char rf[12];
  rofText(rf, sizeof(rf), false);
  header(l, r, rf);

  const bool fpsFirst = (storage::s().unit_primary[0] == 'f');
  num(buf, sizeof(buf), fpsFirst ? sh.fps : sh.mps, fpsFirst ? 1 : 2);
  bigValue(12, buf, fpsFirst ? "FPS" : "M/S");

  char a[20], b[20];
  num(a, sizeof(a), fpsFirst ? sh.mps : sh.fps, fpsFirst ? 2 : 1);
  snprintf(l, sizeof(l), "%s %s", a, fpsFirst ? "M/S" : "FPS");
  num(b, sizeof(b), sh.joule, 3);
  snprintf(r, sizeof(r), "%s J", b);
  s_cv.text(0, 44, l, 1);
  s_cv.textRight(oled::W - 1, 44, r, 1);

  char wt[12];
  const double g = (double)storage::s().bb_weight_g;
  if (g < 1.0) snprintf(wt, sizeof(wt), ".%02dG", (int)(g * 100.0 + 0.5));
  else         snprintf(wt, sizeof(wt), "%.2fG", g);
  const int budget = oled::W - oled::Canvas::textWidth(wt, 1) - 3;
  shotmath::Stats st = measure::stats();
  l[0] = 0;
  if (st.n > 1) {
    const double k = fpsFirst ? shotmath::MPS_TO_FPS : 1.0;
    const double av = st.avg * k, sd = st.sd * k;
    const int dec = fpsFirst ? 1 : 2;
    snprintf(l, sizeof(l), "AVG %.*f  SD %.2f", dec, av, sd);
    if (oled::Canvas::textWidth(l, 1) > budget)
      snprintf(l, sizeof(l), "AVG %.1f SD %.2f", av, sd);
    if (oled::Canvas::textWidth(l, 1) > budget)
      snprintf(l, sizeof(l), "AVG %.1f SD %.1f", av, sd);
    if (oled::Canvas::textWidth(l, 1) > budget)
      snprintf(l, sizeof(l), "AVG %.0f SD %.1f", av, sd);
    if (oled::Canvas::textWidth(l, 1) > budget)
      snprintf(l, sizeof(l), "AVG %.0f", av);
  }
  if (l[0]) s_cv.text(0, 56, l, 1);
  s_cv.textRight(oled::W - 1, 56, wt, 1);
  footerNote();
}

void drawStats() {
  char l[26], a[16], b[16];
  shotmath::Stats st = measure::stats();
  snprintf(l, sizeof(l), "STATS  N %lu", (unsigned long)st.n);
  header(l, nullptr);
  if (st.n == 0) {
    s_cv.textCenter(0, oled::W - 1, 28, "NO SHOTS YET", 1);
    return;
  }
  const bool fpsFirst = (storage::s().unit_primary[0] == 'f');
  const double k = fpsFirst ? shotmath::MPS_TO_FPS : 1.0;
  const int dec = fpsFirst ? 1 : 2;

  num(a, sizeof(a), st.avg * k, dec);
  bigValue(11, a, fpsFirst ? "FPS" : "M/S");

  num(a, sizeof(a), st.min * k, dec);
  num(b, sizeof(b), st.max * k, dec);
  snprintf(l, sizeof(l), "MIN %s", a);
  s_cv.text(0, 40, l, 1);
  snprintf(l, sizeof(l), "MAX %s", b);
  s_cv.textRight(oled::W - 1, 40, l, 1);

  num(a, sizeof(a), st.sd * k, 2);
  num(b, sizeof(b), st.es * k, 2);
  snprintf(l, sizeof(l), "SD %s  ES %s", a, b);
  s_cv.text(0, 49, l, 1);

  num(a, sizeof(a), st.avg_j, 3);
  snprintf(l, sizeof(l), "%s J", a);
  s_cv.text(0, 57, l, 1);
  char rf[16];
  rofText(rf, sizeof(rf), true);
  s_cv.textRight(oled::W - 1, 57, rf, 1);
}

void drawInfo() {
  char l[26];
  header("INFO", FW_VERSION);
  const GateHealth& ha = selftest::health(0);
  const GateHealth& hb = selftest::health(1);
  snprintf(l, sizeof(l), "A %d/%d MV", ha.lit_mV, ha.signal_mV);
  s_cv.text(0, 12, l, 1);
  snprintf(l, sizeof(l), "B %d/%d MV", hb.lit_mV, hb.signal_mV);
  s_cv.text(0, 21, l, 1);
  snprintf(l, sizeof(l), "DIST %.2f MM", (double)storage::s().gate_distance_mm);
  s_cv.text(0, 30, l, 1);
  snprintf(l, sizeof(l), "BB %.3f G", (double)storage::s().bb_weight_g);
  s_cv.text(0, 39, l, 1);
  String ip = net::ip();
  snprintf(l, sizeof(l), "%s", ip.c_str());
  s_cv.text(0, 48, l, 1);
  String ss = net::ssid();
  snprintf(l, sizeof(l), "%s", ss.c_str());
  s_cv.text(0, 57, l, 1);
  if (selftest::anyWarning()) s_cv.textRight(oled::W - 1, 12, "!", 1);
}

void render() {
  s_cv.clear();
  switch (s_screen) {
    case SC_STATS: drawStats(); break;
    case SC_INFO:  drawInfo();  break;
    default:       drawShot();  break;
  }
}

void pollButton() {
#ifdef PIN_SCREEN_BTN
  const bool now = digitalRead(PIN_SCREEN_BTN) != 0;
  if (!now && s_btnPrev && millis() - s_btnMs > 250) {
    s_btnMs = millis();
    nextScreen();
  }
  s_btnPrev = now;
#endif
}

}

bool present() { return s_have; }
bool enabled() { return s_on && s_have; }

void begin() {
  s_on = storage::s().disp_on;
  memset(s_sent, 0xFF, sizeof(s_sent));
  Wire.begin(PIN_I2C_SDA, PIN_I2C_SCL, I2C_HZ);
  for (uint8_t a : {OLED_ADDR_A, OLED_ADDR_B}) {
    if (probe(a)) { s_addr = a; s_have = true; break; }
  }
  if (!s_have) {
    Wire.end();
    Serial.println("display: not found on I2C (skipped, everything else still works)");
    return;
  }
  s_colOffset = storage::s().disp_sh1106 ? 2 : 0;
  initPanel();
#ifdef PIN_SCREEN_BTN
  pinMode(PIN_SCREEN_BTN, INPUT_PULLUP);
#endif
  Serial.printf("display: found at 0x%02X (%s) SDA=%d SCL=%d\n", s_addr,
                storage::s().disp_sh1106 ? "SH1106" : "SSD1306",
                PIN_I2C_SDA, PIN_I2C_SCL);
  s_redraw = true;
}

void onShot(const Shot& s) {
  portENTER_CRITICAL(&s_mux);
  s_shot = s;
  portEXIT_CRITICAL(&s_mux);
  s_haveShot = true;
  s_screen = SC_SHOT;
  s_redraw = true;
}

void onReject(const char* why) {
  snprintf(s_note, sizeof(s_note), "X %s", why ? why : "");
  s_noteMs = millis();
  s_redraw = true;
}

void onEvent(const char* line) {
  snprintf(s_note, sizeof(s_note), "%s", line ? line : "");
  s_noteMs = millis();
  s_redraw = true;
}

void setEnabled(bool on) {
  s_on = on;
  if (!s_have) return;
  cmd(on ? 0xAF : 0xAE);
  if (on) { memset(s_sent, 0xFF, sizeof(s_sent)); s_redraw = true; }
}

void nextScreen() {
  s_screen = (uint8_t)((s_screen + 1) % SC_COUNT);
  s_redraw = true;
}

String info() {
  if (!s_have) return "display: not found";
  String s = "display: 0x" + String(s_addr, HEX);
  s += storage::s().disp_sh1106 ? " SH1106" : " SSD1306";
  s += s_on ? " on" : " off";
  s += " page " + String((int)s_screen + 1) + "/" + String((int)SC_COUNT);
  return s;
}

void task(void*) {
  uint32_t last = 0;
  for (;;) {
    pollButton();
    const bool due = s_redraw || (millis() - last > 500);
    if (enabled() && due) {
      s_redraw = false;
      last = millis();
      render();
      flushChanged();
    }
    vTaskDelay(pdMS_TO_TICKS(20));
  }
}

}
