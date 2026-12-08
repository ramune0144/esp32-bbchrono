#pragma once

#include <Arduino.h>

#include "config.h"

struct GateHealth {
  int  lit_mV    = 0;
  int  dark_mV   = 0;
  int  signal_mV = 0;
  bool weak      = false;
  bool no_signal = false;
  bool ambient   = false;
  bool adjust_rl = false;
  int  lit_counts  = 0;
  int  dark_counts = 0;
  int  range_counts = 0;
  int  settle_us = 0;
  bool slow      = false;
};

namespace selftest {

void begin();
bool lock(uint32_t waitMs);
void unlock();
bool lock(uint32_t waitMs);
void unlock();
void irLed(bool on);
void irLedGate(uint8_t gate, bool on);
void irPower(int pct);
void irPowerGate(uint8_t g, int pct);
int  irPowerNow(uint8_t g);
int  calibrateIrPower(String& report);
bool calibrateAndSave(String& report);
bool autoCalibrateIfNeeded();
void inhibit(bool on);
int  readGateMv(uint8_t gate);
void runFull();
void tick();
const GateHealth& health(uint8_t gate);
String summary();
bool  anyWarning();

}
