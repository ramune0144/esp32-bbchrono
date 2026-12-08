#include "storage.h"

#include <Preferences.h>
#include <esp_mac.h>
#include <esp_random.h>

namespace storage {
namespace {

Preferences prefs;
Settings g_s;
String g_factoryPass;

const char* NS_MAIN = "chrono";
const char* NS_FACT = "factory";

void loadCStr(Preferences& p, const char* key, char* dst, size_t cap, const char* def) {
  String v = p.isKey(key) ? p.getString(key, def) : String(def);
  strncpy(dst, v.c_str(), cap - 1);
  dst[cap - 1] = 0;
}

float loadFloat(Preferences& p, const char* key, float def) {
  return p.isKey(key) ? p.getFloat(key, def) : def;
}

String genPass() {
  const char* abc = FACTORY_PASS_ALPHABET;
  const size_t n = strlen(abc);
  String out;
  for (int i = 0; i < FACTORY_PASS_LEN; i++) out += abc[esp_random() % n];
  return out;
}

void loadFactory() {
  Preferences fp;
  fp.begin(NS_FACT, false);
  g_factoryPass = fp.isKey("ap_pass") ? fp.getString("ap_pass", "") : String("");
  if (g_factoryPass.length() < AP_PASS_MIN_LEN) {
    g_factoryPass = genPass();
    fp.putString("ap_pass", g_factoryPass);
  }
  fp.end();
}

}

void begin() {
  loadFactory();
  prefs.begin(NS_MAIN, false);
  g_s.gate_distance_mm = loadFloat(prefs, "dist_mm", DEF_GATE_DISTANCE_MM);
  g_s.bb_weight_g      = loadFloat(prefs, "bb_g", DEF_BB_WEIGHT_G);
  g_s.gate_offset_us   = loadFloat(prefs, "goff_us", DEF_GATE_OFFSET_US);
  loadCStr(prefs, "unit",      g_s.unit_primary,  sizeof(g_s.unit_primary),  DEF_UNIT_PRIMARY);
  loadCStr(prefs, "blk_lvl",   g_s.blocked_level, sizeof(g_s.blocked_level), DEF_BLOCKED_LEVEL);
  loadCStr(prefs, "wifi_mode", g_s.wifi_mode,     sizeof(g_s.wifi_mode),     DEF_WIFI_MODE);
  loadCStr(prefs, "ssid",      g_s.sta_ssid,      sizeof(g_s.sta_ssid),      "");
  loadCStr(prefs, "pass",      g_s.sta_pass,      sizeof(g_s.sta_pass),      "");
  g_s.ir_power_a = prefs.isKey("ir_pwr_a") ? prefs.getInt("ir_pwr_a", DEF_IR_POWER) : DEF_IR_POWER;
  g_s.ir_power_b = prefs.isKey("ir_pwr_b") ? prefs.getInt("ir_pwr_b", DEF_IR_POWER) : DEF_IR_POWER;
  g_s.speed_min_mps = loadFloat(prefs, "vmin", DEF_SPEED_MIN_MPS);
  g_s.bb_check = prefs.isKey("bbchk") ? prefs.getBool("bbchk", true) : true;
  g_s.ir_cal_done = prefs.isKey("ircaldn") ? prefs.getBool("ircaldn", false) : false;
  g_s.disp_on = prefs.isKey("dispon") ? prefs.getBool("dispon", true) : true;
  g_s.disp_rot = prefs.isKey("disprot") ? prefs.getBool("disprot", false) : false;
  g_s.disp_sh1106 = prefs.isKey("dispsh") ? prefs.getBool("dispsh", false) : false;
  loadCStr(prefs, "host",      g_s.hostname,      sizeof(g_s.hostname),      DEF_HOSTNAME);
  loadCStr(prefs, "ap_pass",   g_s.ap_pass,       sizeof(g_s.ap_pass),       "");
}

Settings& s() { return g_s; }

void save() {
  prefs.putFloat("dist_mm", g_s.gate_distance_mm);
  prefs.putFloat("bb_g", g_s.bb_weight_g);
  prefs.putFloat("goff_us", g_s.gate_offset_us);
  prefs.putString("unit", g_s.unit_primary);
  prefs.putString("blk_lvl", g_s.blocked_level);
  prefs.putString("wifi_mode", g_s.wifi_mode);
  prefs.putFloat("vmin", g_s.speed_min_mps);
  prefs.putBool("bbchk", g_s.bb_check);
  prefs.putBool("ircaldn", g_s.ir_cal_done);
  prefs.putBool("dispon", g_s.disp_on);
  prefs.putBool("disprot", g_s.disp_rot);
  prefs.putBool("dispsh", g_s.disp_sh1106);
  prefs.putString("ssid", g_s.sta_ssid);
  prefs.putString("pass", g_s.sta_pass);
  prefs.putInt("ir_pwr_a", g_s.ir_power_a);
  prefs.putInt("ir_pwr_b", g_s.ir_power_b);
  prefs.putString("host", g_s.hostname);
  prefs.putString("ap_pass", g_s.ap_pass);
}

void factoryReset() {
  prefs.clear();
  g_s = Settings();
  save();
}

static bool isOneOf(const String& v, const char* a, const char* b, const char* c) {
  return v == a || v == b || (c && v == c);
}

bool setValue(const String& key, const String& value, String& err) {
  if (key == "gate_distance_mm" || key == "dist_mm") {
    float f = value.toFloat();
    if (f < GATE_DISTANCE_MIN_MM || f > GATE_DISTANCE_MAX_MM) {
      err = "gate_distance_mm must be between 20.00 and 150.00";
      return false;
    }
    g_s.gate_distance_mm = f;
  } else if (key == "bb_weight_g" || key == "bb_g") {
    float f = value.toFloat();
    if (f < BB_WEIGHT_MIN_G || f > BB_WEIGHT_MAX_G) {
      err = "bb_weight_g must be between 0.10 and 1.00";
      return false;
    }
    g_s.bb_weight_g = f;
  } else if (key == "gate_offset_us") {
    float f = value.toFloat();
    if (f < -GATE_OFFSET_MAX_US || f > GATE_OFFSET_MAX_US) {
      err = "gate_offset_us is outside +/-50";
      return false;
    }
    g_s.gate_offset_us = f;
  } else if (key == "unit_primary" || key == "unit") {
    if (!isOneOf(value, "fps", "mps", nullptr)) { err = "unit must be fps or mps"; return false; }
    strncpy(g_s.unit_primary, value.c_str(), sizeof(g_s.unit_primary) - 1);
  } else if (key == "blocked_level") {
    if (!isOneOf(value, "auto", "HIGH", "LOW")) { err = "blocked_level must be auto/HIGH/LOW"; return false; }
    strncpy(g_s.blocked_level, value.c_str(), sizeof(g_s.blocked_level) - 1);
    g_s.blocked_level[sizeof(g_s.blocked_level) - 1] = 0;
  } else if (key == "wifi_mode") {
    if (!isOneOf(value, "auto", "ap_only", "off")) { err = "wifi_mode must be auto/ap_only/off"; return false; }
    strncpy(g_s.wifi_mode, value.c_str(), sizeof(g_s.wifi_mode) - 1);
    g_s.wifi_mode[sizeof(g_s.wifi_mode) - 1] = 0;
  } else if (key == "hostname") {
    if (value.length() < 1 || value.length() > sizeof(g_s.hostname) - 1) { err = "hostname too long"; return false; }
    for (size_t i = 0; i < value.length(); i++) {
      char c = value[i];
      if (!(isalnum((int)c) || c == '-')) { err = "hostname may only use a-z 0-9 and -"; return false; }
    }
    strncpy(g_s.hostname, value.c_str(), sizeof(g_s.hostname) - 1);
    g_s.hostname[sizeof(g_s.hostname) - 1] = 0;
  } else if (key == "ir_power" || key == "ir_power_a" || key == "ir_power_b") {
    const int v = value.toInt();
    if (v < IR_POWER_MIN || v > 100) { err = key + " must be between 2 and 100"; return false; }
    if (key != "ir_power_b") g_s.ir_power_a = v;
    if (key != "ir_power_a") g_s.ir_power_b = v;
  } else if (key == "speed_min_mps") {
    const double v = value.toFloat();
    if (v < SPEED_MIN_FLOOR_MPS || v > SPEED_MIN_CEIL_MPS) {
      err = "speed_min_mps must be between 0.1 and 50"; return false;
    }
    g_s.speed_min_mps = (float)v;
  } else if (key == "ir_cal_done") {
    String v = value; v.toLowerCase();
    g_s.ir_cal_done = (v == "on" || v == "1" || v == "true");
  } else if (key == "disp_on" || key == "disp_rot" || key == "disp_sh1106") {
    String v = value; v.toLowerCase();
    const bool on = (v == "on" || v == "1" || v == "true");
    if (key == "disp_on") g_s.disp_on = on;
    else if (key == "disp_rot") g_s.disp_rot = on;
    else g_s.disp_sh1106 = on;
  } else if (key == "bb_check") {
    String v = value; v.toLowerCase();
    if (v == "on" || v == "1" || v == "true")       g_s.bb_check = true;
    else if (v == "off" || v == "0" || v == "false") g_s.bb_check = false;
    else { err = "bb_check must be on or off"; return false; }
  } else {
    err = "unknown key " + key;
    return false;
  }
  save();
  return true;
}

String getValue(const String& key) {
  if (key == "gate_distance_mm") return String(g_s.gate_distance_mm, 2);
  if (key == "bb_weight_g")      return String(g_s.bb_weight_g, 3);
  if (key == "gate_offset_us")   return String(g_s.gate_offset_us, 2);
  if (key == "unit_primary")     return g_s.unit_primary;
  if (key == "blocked_level")    return g_s.blocked_level;
  if (key == "wifi_mode")        return g_s.wifi_mode;
  if (key == "sta_ssid")         return g_s.sta_ssid;
  if (key == "hostname")         return g_s.hostname;
  if (key == "ir_power_a")       return String(g_s.ir_power_a);
  if (key == "ir_power_b")       return String(g_s.ir_power_b);
  if (key == "speed_min_mps")    return String(g_s.speed_min_mps, 2);
  if (key == "bb_check")         return g_s.bb_check ? "on" : "off";
  if (key == "ir_cal_done")      return g_s.ir_cal_done ? "on" : "off";
  if (key == "disp_on")          return g_s.disp_on ? "on" : "off";
  if (key == "disp_rot")         return g_s.disp_rot ? "on" : "off";
  if (key == "disp_sh1106")      return g_s.disp_sh1106 ? "on" : "off";
  return "";
}

String factoryPass() { return g_factoryPass; }

String regenFactoryPass() {
  Preferences fp;
  fp.begin(NS_FACT, false);
  g_factoryPass = genPass();
  fp.putString("ap_pass", g_factoryPass);
  fp.end();
  return g_factoryPass;
}

String effectiveApPass() {
  if (strlen(g_s.ap_pass) >= AP_PASS_MIN_LEN) return String(g_s.ap_pass);
  return g_factoryPass;
}

bool setApPass(const String& newPass, String& err) {
  if (newPass.length() == 0 || newPass == "factory") {
    g_s.ap_pass[0] = 0;
    save();
    return true;
  }
  if (newPass.length() < AP_PASS_MIN_LEN || newPass.length() > AP_PASS_MAX_LEN) {
    err = "AP password must be 8-63 characters (WPA2 requirement)";
    return false;
  }
  strncpy(g_s.ap_pass, newPass.c_str(), sizeof(g_s.ap_pass) - 1);
  g_s.ap_pass[sizeof(g_s.ap_pass) - 1] = 0;
  save();
  return true;
}

String macString() {
  uint8_t mac[6];
  esp_read_mac(mac, ESP_MAC_WIFI_STA);
  char buf[18];
  snprintf(buf, sizeof(buf), "%02X:%02X:%02X:%02X:%02X:%02X",
           mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
  return String(buf);
}

String apSsid() {
  uint8_t mac[6];
  esp_read_mac(mac, ESP_MAC_WIFI_STA);
  char buf[16];
  snprintf(buf, sizeof(buf), "Chrono-%02X%02X", mac[4], mac[5]);
  return String(buf);
}

String wifiQrPayload() {
  String pass = effectiveApPass(), esc;
  for (size_t i = 0; i < pass.length(); i++) {
    char c = pass[i];
    if (c == '\\' || c == ';' || c == ',' || c == ':' || c == '"') esc += '\\';
    esc += c;
  }
  return "WIFI:T:WPA;S:" + apSsid() + ";P:" + esc + ";;";
}

}
