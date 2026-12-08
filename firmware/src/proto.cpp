#include "proto.h"

#include <ArduinoJson.h>

#include "gates.h"
#include "net.h"
#include "selftest.h"
#include "storage.h"

namespace proto {
namespace {

bool s_rebootReq = false;

char          s_cliBuf[CLI_LINE_MAX + 1] = {0};
volatile bool s_cliReq = false;
Src           s_cliSrc = SRC_SERIAL;

String jstr(const String& v) {
  String o = "\"";
  for (size_t i = 0; i < v.length(); i++) {
    char c = v[i];
    if (c == '"' || c == '\\') { o += '\\'; o += c; }
    else if (c == '\n') o += "\\n";
    else if ((uint8_t)c < 0x20) o += " ";
    else o += c;
  }
  o += "\"";
  return o;
}

String num(double v, int dec) {
  if (isnan(v) || isinf(v)) return "0";
  return String(v, dec);
}

String healthJson(uint8_t g) {
  const GateHealth& h = selftest::health(g);
  String s = "{\"lit_mV\":" + String(h.lit_mV) +
             ",\"dark_mV\":" + String(h.dark_mV) +
             ",\"signal_mV\":" + String(h.signal_mV) +
             ",\"blocked\":" + String(gates::gateBlockedNow(g) ? "true" : "false") +
             ",\"weak\":" + String(h.weak ? "true" : "false") +
             ",\"no_signal\":" + String(h.no_signal ? "true" : "false") +
             ",\"ambient\":" + String(h.ambient ? "true" : "false") +
             ",\"adjust_rl\":" + String(h.adjust_rl ? "true" : "false") + "}";
  return s;
}

}

String shotJson(const Shot& s) {
  String o = "{\"type\":\"shot\",\"idx\":" + String(s.idx);
  o += ",\"dir\":\"" + String(s.dirAtoB ? "A>B" : "B>A") + "\"";
  o += ",\"dt_us\":" + num(s.dt_us, 2);
  o += ",\"mps\":" + num(s.mps, 2);
  o += ",\"fps\":" + num(s.fps, 1);
  o += ",\"j\":" + num(s.joule, 3);
  o += ",\"shadow1_us\":" + num(s.shadow1_us, 1);
  o += ",\"shadow2_us\":" + num(s.shadow2_us, 1);
  o += ",\"suspect\":" + String(s.suspect ? "true" : "false");
  o += ",\"t_ms\":" + String(s.t_ms);
  o += "}";
  return o;
}

String statusJson() {
  shotmath::Stats st = measure::stats();
  String o = "{\"type\":\"status\"";
  o += ",\"mode\":" + jstr(net::modeName());
  o += ",\"ip\":" + jstr(net::ip());
  o += ",\"ssid\":" + jstr(net::ssid());
  o += ",\"rssi\":" + String(net::rssi());
  o += ",\"clients\":" + String(net::apClients());
  o += ",\"hostname\":" + jstr(net::hostname());
  o += ",\"beam_blocked\":" + String(gates::beamBlockedTooLong() ? "true" : "false");
  o += ",\"gates\":[" + healthJson(0) + "," + healthJson(1) + "]";
  o += ",\"stats\":{\"n\":" + String(st.n) +
       ",\"avg\":" + num(st.avg, 2) +
       ",\"min\":" + num(st.min, 2) +
       ",\"max\":" + num(st.max, 2) +
       ",\"es\":" + num(st.es, 2) +
       ",\"sd\":" + num(st.sd, 2) +
       ",\"avg_j\":" + num(st.avg_j, 3) + "}";
  o += ",\"rof\":" + num(measure::rof(), 1);
  o += ",\"rejected\":" + String(measure::rejectedCount());
  o += ",\"gate_errors\":" + String(gates::errorCount());
  o += ",\"uptime_ms\":" + String(millis());
  o += ",\"heap\":" + String((uint32_t)ESP.getFreeHeap());
  o += "}";
  return o;
}

String configJson() {
  Settings& s = storage::s();
  String o = "{\"type\":\"config\",\"proto_version\":" + String(PROTO_VERSION);
  o += ",\"fw\":" + jstr(FW_VERSION);
  o += ",\"gate_distance_mm\":" + num(s.gate_distance_mm, 2);
  o += ",\"bb_weight_g\":" + num(s.bb_weight_g, 3);
  o += ",\"gate_offset_us\":" + num(s.gate_offset_us, 2);
  o += ",\"unit_primary\":" + jstr(s.unit_primary);
  o += ",\"blocked_level\":" + jstr(s.blocked_level);
  o += ",\"speed_min_mps\":" + num(s.speed_min_mps, 2);
  o += ",\"bb_check\":" + String(s.bb_check ? "true" : "false");
  o += ",\"second_gate_timeout_ms\":" + num(gates::secondGateTimeoutUs() / 1000.0, 1);
  o += ",\"blocked_level_now\":" + jstr(gates::blockedLevel() ? "HIGH" : "LOW");
  o += ",\"wifi_mode\":" + jstr(s.wifi_mode);
  o += ",\"hostname\":" + jstr(s.hostname);
  o += ",\"sta_ssid\":" + jstr(s.sta_ssid);
  o += ",\"ap_ssid\":" + jstr(storage::apSsid());
  o += ",\"ap_pass_custom\":" + String(strlen(s.ap_pass) >= AP_PASS_MIN_LEN ? "true" : "false");
  o += ",\"mac\":" + jstr(storage::macString());
  o += ",\"fixed_direction\":" + String(FIXED_DIRECTION ? "true" : "false");
  o += ",\"history_size\":" + String(HISTORY_SIZE);
  o += ",\"ir_power_a\":" + String(s.ir_power_a);
  o += ",\"ir_power_b\":" + String(s.ir_power_b);
  o += ",\"ir_cal_done\":" + String(s.ir_cal_done ? "true" : "false");
  o += ",\"speed_range\":[" + num(storage::s().speed_min_mps, 2) + "," +
       num(SPEED_MAX_MPS, 0) + "]";
  o += "}";
  return o;
}

String historyJson() {
  String o = "{\"type\":\"history\",\"shots\":[";
  int n = measure::count();
  for (int i = 0; i < n; i++) {
    if (i) o += ",";
    const Shot& s = measure::at(i);
    o += "{\"idx\":" + String(s.idx) +
         ",\"dir\":\"" + String(s.dirAtoB ? "A>B" : "B>A") + "\"" +
         ",\"dt_us\":" + num(s.dt_us, 2) +
         ",\"mps\":" + num(s.mps, 2) +
         ",\"fps\":" + num(s.fps, 1) +
         ",\"j\":" + num(s.joule, 3) +
         ",\"shadow1_us\":" + num(s.shadow1_us, 1) +
         ",\"shadow2_us\":" + num(s.shadow2_us, 1) +
         ",\"suspect\":" + String(s.suspect ? "true" : "false") +
         ",\"t_ms\":" + String(s.t_ms) + "}";
  }
  o += "]}";
  return o;
}

String apInfoJson() {
  String o = "{\"type\":\"apinfo\"";
  o += ",\"ssid\":" + jstr(storage::apSsid());
  o += ",\"pass\":" + jstr(storage::effectiveApPass());
  o += ",\"factory\":" + jstr(storage::factoryPass());
  o += ",\"qr\":" + jstr(storage::wifiQrPayload());
  o += "}";
  return o;
}

bool takeRebootRequest() {
  if (!s_rebootReq) return false;
  s_rebootReq = false;
  return true;
}

bool takeCliRequest(String& line, Src& src) {
  if (!s_cliReq) return false;
  line = s_cliBuf;
  src  = s_cliSrc;
  s_cliReq = false;
  return true;
}

String okJson(const String& cmd)  { return "{\"type\":\"ok\",\"cmd\":" + jstr(cmd) + "}"; }
String errJson(const String& cmd, const String& msg) {
  return "{\"type\":\"err\",\"cmd\":" + jstr(cmd) + ",\"msg\":" + jstr(msg) + "}";
}
String eventJson(const String& name, const String& msg) {
  return "{\"type\":\"event\",\"name\":" + jstr(name) + ",\"msg\":" + jstr(msg) + "}";
}

String csvHeader() {
  return "# shot,idx,dir,dt_us,mps,fps,joule,shadow1_us,shadow2_us,suspect";
}

String csvLine(const Shot& s) {
  String o = "shot," + String(s.idx) + "," + (s.dirAtoB ? "A>B" : "B>A") + ",";
  o += num(s.dt_us, 2) + "," + num(s.mps, 2) + "," + num(s.fps, 1) + "," + num(s.joule, 3) + ",";
  o += num(s.shadow1_us, 1) + "," + num(s.shadow2_us, 1) + "," + (s.suspect ? "1" : "0");
  return o;
}

String handleCommand(const String& line, Src src) {
  JsonDocument doc;
  DeserializationError e = deserializeJson(doc, line);
  if (e) return errJson("", String("bad JSON: ") + e.c_str());

  String cmd = doc["cmd"] | "";
  if (cmd.length() == 0) return errJson("", "missing cmd field");

  if (cmd == "hello") {
    return configJson() + "\n" + historyJson() + "\n" + statusJson();
  }
  if (cmd == "get_config")  return configJson();
  if (cmd == "get_history") return historyJson();
  if (cmd == "get_status")  return statusJson();

  if (cmd == "set") {
    String key = doc["key"] | "";
    String value;
    JsonVariant v = doc["value"];
    if (v.is<const char*>())  value = String((const char*)v);
    else if (v.is<bool>())    value = v.as<bool>() ? "1" : "0";
    else if (v.is<float>())   value = String(v.as<float>(), 4);
    else                      value = String(v.as<long>());
    String err;
    if (!storage::setValue(key, value, err)) return errJson(cmd, err);
    if (key == "blocked_level") {
      String bl = storage::s().blocked_level;
      if (bl == "HIGH") gates::setBlockedLevel(true);
      else if (bl == "LOW") gates::setBlockedLevel(false);
      else gates::autoDetectBlockedLevel();
    }
    if (key == "wifi_mode") net::applyMode();
    return okJson(cmd) + "\n" + configJson();
  }

  if (cmd == "clear") { measure::clear(); return okJson(cmd) + "\n" + statusJson(); }

  if (cmd == "cli") {
    String l = doc["line"] | "";
    l.trim();
    if (l.length() == 0)           return errJson(cmd, "empty command");
    if (l.length() > CLI_LINE_MAX) return errJson(cmd, "command too long");
    if (s_cliReq)                  return errJson(cmd, "previous command still running");
    if (src == SRC_WS) {
      String head = l;
      const int sp = head.indexOf(' ');
      if (sp > 0) head = head.substring(0, sp);
      head.toLowerCase();
      if (head == "ap" || head == "label" || head == "factory")
        return errJson(cmd, head + " is USB only (it prints the AP password)");
    }
    strncpy(s_cliBuf, l.c_str(), CLI_LINE_MAX);
    s_cliBuf[CLI_LINE_MAX] = 0;
    s_cliSrc = src;
    s_cliReq = true;
    return "";
  }

  if (cmd == "selftest") {
    selftest::runFull();
    return okJson(cmd) + "\n" + statusJson();
  }

  if (cmd == "wifi_scan") { net::startScan(); return okJson(cmd); }

  if (cmd == "wifi_set") {
    String ss = doc["ssid"] | "";
    String pw = doc["pass"] | "";
    if (ss.length() == 0) return errJson(cmd, "ssid required");
    net::setStaCreds(ss, pw);
    return okJson(cmd) + "\n" + configJson();
  }

  if (cmd == "wifi_forget") { net::forgetSta(); return okJson(cmd) + "\n" + configJson(); }

  if (cmd == "ap_info") {
    if (src == SRC_WS) {
      String auth = doc["auth"] | "";
      if (auth != storage::effectiveApPass()) return errJson(cmd, "current password is wrong");
    }
    return apInfoJson();
  }

  if (cmd == "ap_pass") {
    String np = doc["new"] | "";
    if (src == SRC_WS) {
      String auth = doc["auth"] | "";
      if (auth != storage::effectiveApPass()) return errJson(cmd, "current password is wrong");
    }
    String err;
    if (!storage::setApPass(np, err)) return errJson(cmd, err);
    return okJson(cmd) + "\n" + configJson();
  }

  if (cmd == "factory_reset") {
    if (!(doc["confirm"] | false)) return errJson(cmd, "send confirm:true");
    storage::factoryReset();
    s_rebootReq = true;
    return okJson(cmd) + "\n" + eventJson("reboot", "settings cleared, rebooting");
  }

  if (cmd == "factory_regen") {
    if (src != SRC_SERIAL) return errJson(cmd, "USB only");
    if (String(doc["confirm"] | "") != "CONFIRM") return errJson(cmd, "send confirm:\"CONFIRM\"");
    String p = storage::regenFactoryPass();
    return okJson(cmd) + "\n" + eventJson("factory_pass", p);
  }

  if (cmd == "reboot") {
    s_rebootReq = true;
    return okJson(cmd) + "\n" + eventJson("reboot", "rebooting");
  }

  return errJson(cmd, "unknown command");
}

}
