#pragma once

#include <Arduino.h>

#include "config.h"

struct Settings {
  float gate_distance_mm = DEF_GATE_DISTANCE_MM;
  float bb_weight_g      = DEF_BB_WEIGHT_G;
  float gate_offset_us   = DEF_GATE_OFFSET_US;
  char  unit_primary[4]  = DEF_UNIT_PRIMARY;
  char  blocked_level[6] = DEF_BLOCKED_LEVEL;
  char  wifi_mode[8]     = DEF_WIFI_MODE;
  char  sta_ssid[33]     = "";
  char  sta_pass[65]     = "";
  char  hostname[25]     = DEF_HOSTNAME;
  char  ap_pass[64]      = "";
  int   ir_power_a       = DEF_IR_POWER;
  int   ir_power_b       = DEF_IR_POWER;
  float speed_min_mps    = DEF_SPEED_MIN_MPS;
  bool  bb_check         = true;
  bool  ir_cal_done      = false;
  bool  disp_on          = true;
  bool  disp_rot         = false;
  bool  disp_sh1106      = false;
};

namespace storage {

void begin();
Settings& s();
void save();
void factoryReset();

bool setValue(const String& key, const String& value, String& err);
String getValue(const String& key);

String factoryPass();
String regenFactoryPass();
String effectiveApPass();
bool   setApPass(const String& newPass, String& err);
String apSsid();
String macString();
String wifiQrPayload();

}
