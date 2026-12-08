#pragma once

#include <Arduino.h>

#include "config.h"
#include "gates.h"
#include "shotmath.h"

struct Shot {
  uint32_t idx        = 0;
  uint32_t t_ms       = 0;
  bool     dirAtoB    = true;
  double   dt_us      = 0;
  double   mps        = 0;
  double   fps        = 0;
  double   joule      = 0;
  double   shadow1_us = 0;
  double   shadow2_us = 0;
  bool     suspect    = false;
};

namespace measure {

void begin();

bool process(const RawEvent& ev, Shot& out, shotmath::Reject& reject);

void clear();

int  count();
const Shot& at(int i);

shotmath::Stats stats();
double   rof();
uint32_t totalShots();
uint32_t rejectedCount();
const char* rejectName(shotmath::Reject r);
String rejectDetail(shotmath::Reject r, const Shot& s);

shotmath::Params params();

}
