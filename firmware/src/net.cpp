#include "net.h"

#include <DNSServer.h>
#include <ESPmDNS.h>
#include <WiFi.h>

#include "storage.h"

namespace net {
namespace {

enum Phase : uint8_t {
  PH_OFF = 0,
  PH_STA_CONNECTING,
  PH_STA_OK,
  PH_STA_RETRY_WAIT,
  PH_AP,
  PH_AP_TRY_STA,
};

Phase     s_phase = PH_OFF;
uint32_t  s_phaseStart = 0;
uint32_t  s_retryDelay = STA_RETRY_MIN_MS;
uint32_t  s_lastApTry  = 0;
bool      s_mdnsUp     = false;
bool      s_apUp       = false;
bool      s_wifiUp     = false;
DNSServer s_dns;
bool      s_dnsUp      = false;
bool      s_scanning   = false;
String    s_scanJson;
bool      s_scanReady  = false;

String modeStr() { return String(storage::s().wifi_mode); }

void stopMdns() {
  if (s_mdnsUp) { MDNS.end(); s_mdnsUp = false; }
}

void startMdns() {
  stopMdns();
  String h = storage::s().hostname;
  if (MDNS.begin(h.c_str())) {
    MDNS.addService("http", "tcp", 80);
    s_mdnsUp = true;
  }
}

void stopAp() {
  if (s_dnsUp) { s_dns.stop(); s_dnsUp = false; }
  if (s_apUp)  { WiFi.softAPdisconnect(true); s_apUp = false; }
}

void startAp() {
  String ssid = storage::apSsid();
  String pass = storage::effectiveApPass();
  if (pass.length() < AP_PASS_MIN_LEN) pass = storage::factoryPass();

  WiFi.mode(WIFI_AP);
  s_wifiUp = true;
  IPAddress ip(AP_IP_OCTETS), gw(AP_IP_OCTETS), mask(255, 255, 255, 0);
  WiFi.setTxPower(WIFI_POWER_19_5dBm);
  WiFi.softAPConfig(ip, gw, mask);
  WiFi.softAP(ssid.c_str(), pass.c_str(), AP_CHANNEL, 0, AP_MAX_CLIENTS);
  s_apUp = true;

  s_dns.setErrorReplyCode(DNSReplyCode::NoError);
  s_dnsUp = s_dns.start(53, "*", ip);

  startMdns();
  s_phase = PH_AP;
  s_phaseStart = millis();
  s_lastApTry = millis();
}

void startSta(bool keepAp) {
  Settings& st = storage::s();
  WiFi.mode(keepAp ? WIFI_AP_STA : WIFI_STA);
  s_wifiUp = true;
  WiFi.setHostname(st.hostname);
  WiFi.setSleep(false);
  WiFi.setTxPower(WIFI_POWER_19_5dBm);
  WiFi.begin(st.sta_ssid, st.sta_pass);
  s_phase = keepAp ? PH_AP_TRY_STA : PH_STA_CONNECTING;
  s_phaseStart = millis();
}

void onStaConnected() {
  stopAp();
  WiFi.mode(WIFI_STA);
  startMdns();
  s_phase = PH_STA_OK;
  s_retryDelay = STA_RETRY_MIN_MS;
}

void pollScan() {
  if (!s_scanning) return;
  int n = WiFi.scanComplete();
  if (n == WIFI_SCAN_RUNNING || n == WIFI_SCAN_FAILED) {
    if (n == WIFI_SCAN_FAILED) { s_scanning = false; }
    return;
  }
  String out = "{\"type\":\"scan\",\"nets\":[";
  int shown = 0;
  for (int i = 0; i < n && shown < 20; i++) {
    String ss = WiFi.SSID(i);
    if (ss.length() == 0) continue;
    ss.replace("\\", "\\\\");
    ss.replace("\"", "\\\"");
    if (shown++) out += ",";
    out += "{\"ssid\":\"" + ss + "\",\"rssi\":" + String(WiFi.RSSI(i)) +
           ",\"open\":" + (WiFi.encryptionType(i) == WIFI_AUTH_OPEN ? "true" : "false") + "}";
  }
  out += "]}";
  WiFi.scanDelete();
  s_scanJson  = out;
  s_scanReady = true;
  s_scanning  = false;
}

}

void begin() {
  WiFi.persistent(false);
  applyMode();
}

void applyMode() {
  String m = modeStr();
  stopAp();
  stopMdns();
  if (m == "off") {
    if (s_wifiUp) {
      WiFi.disconnect(true, true);
      WiFi.mode(WIFI_OFF);
      s_wifiUp = false;
    }
    s_phase = PH_OFF;
    return;
  }
  if (m == "ap_only" || strlen(storage::s().sta_ssid) == 0) {
    startAp();
    return;
  }
  startSta(false);
}

void poll() {
  pollScan();
  if (s_dnsUp) s_dns.processNextRequest();

  uint32_t now = millis();
  switch (s_phase) {
    case PH_STA_CONNECTING:
      if (WiFi.status() == WL_CONNECTED) { onStaConnected(); }
      else if ((uint32_t)(now - s_phaseStart) > STA_CONNECT_TIMEOUT_MS) {
        WiFi.disconnect(true);
        startAp();
      }
      break;

    case PH_STA_OK:
      if (WiFi.status() != WL_CONNECTED) {
        stopMdns();
        s_phase = PH_STA_RETRY_WAIT;
        s_phaseStart = now;
      }
      break;

    case PH_STA_RETRY_WAIT:
      if ((uint32_t)(now - s_phaseStart) > s_retryDelay) {
        s_retryDelay = s_retryDelay * 2;
        if (s_retryDelay > STA_RETRY_MAX_MS) s_retryDelay = STA_RETRY_MAX_MS;
        startSta(false);
      }
      break;

    case PH_AP:
      if (modeStr() == "auto" && strlen(storage::s().sta_ssid) > 0 &&
          (uint32_t)(now - s_lastApTry) > AP_RETRY_STA_MS &&
          WiFi.softAPgetStationNum() == 0) {
        s_lastApTry = now;
        startSta(true);
      }
      break;

    case PH_AP_TRY_STA:
      if (WiFi.status() == WL_CONNECTED) { onStaConnected(); }
      else if ((uint32_t)(now - s_phaseStart) > STA_CONNECT_TIMEOUT_MS) {
        WiFi.disconnect(true);
        WiFi.mode(WIFI_AP);
        s_phase = PH_AP;
        s_lastApTry = now;
      }
      break;

    default:
      break;
  }
}

Mode mode() {
  switch (s_phase) {
    case PH_OFF: return MODE_OFF;
    case PH_STA_OK: return MODE_STA;
    default: return s_apUp ? MODE_AP : MODE_STA;
  }
}

const char* modeName() {
  switch (mode()) {
    case MODE_STA: return "Station";
    case MODE_AP:  return "AP";
    default:       return "Off";
  }
}

bool staConnected() { return s_wifiUp && WiFi.status() == WL_CONNECTED; }

String ip() {
  if (!s_wifiUp)         return "";
  if (mode() == MODE_AP) return WiFi.softAPIP().toString();
  if (staConnected())    return WiFi.localIP().toString();
  return "";
}

String ssid() {
  if (mode() == MODE_AP) return storage::apSsid();
  if (staConnected())    return WiFi.SSID();
  return String(storage::s().sta_ssid);
}

int rssi()      { return staConnected() ? WiFi.RSSI() : 0; }
int apClients() { return (s_wifiUp && s_apUp) ? WiFi.softAPgetStationNum() : 0; }
String hostname() { return String(storage::s().hostname); }

void setStaCreds(const String& ss, const String& pass) {
  Settings& st = storage::s();
  strncpy(st.sta_ssid, ss.c_str(), sizeof(st.sta_ssid) - 1);
  st.sta_ssid[sizeof(st.sta_ssid) - 1] = 0;
  strncpy(st.sta_pass, pass.c_str(), sizeof(st.sta_pass) - 1);
  st.sta_pass[sizeof(st.sta_pass) - 1] = 0;
  storage::save();
  if (modeStr() != "off") startSta(false);
}

void forgetSta() {
  Settings& st = storage::s();
  st.sta_ssid[0] = 0;
  st.sta_pass[0] = 0;
  storage::save();
  if (modeStr() != "off") { WiFi.disconnect(true); startAp(); }
}

void startScan() {
  if (s_scanning || s_phase == PH_OFF) return;
  if (!s_wifiUp) return;
  WiFi.scanDelete();
  if (WiFi.scanNetworks(true) == WIFI_SCAN_RUNNING) s_scanning = true;
}

bool takeScanResult(String& json) {
  if (!s_scanReady) return false;
  json = s_scanJson;
  s_scanReady = false;
  return true;
}

String bootSummary() {
  String out = String("Wi-Fi mode: ") + modeName();
  if (mode() == MODE_AP) {
    out += "\nAP SSID: " + storage::apSsid() + "  PASS: " + storage::effectiveApPass();
    out += "\nURL: http://" + ip() + "  or  http://" + hostname() + ".local";
  } else if (staConnected()) {
    out += "\nSSID: " + ssid() + "  IP: " + ip() + "  RSSI: " + String(rssi());
    out += "\nURL: http://" + ip() + "  or  http://" + hostname() + ".local";
  } else if (mode() == MODE_OFF) {
    out += "\n(Wi-Fi is off, use USB Web Serial)";
  } else {
    out += "\nConnecting to " + String(storage::s().sta_ssid) + " ...";
  }
  return out;
}

}
