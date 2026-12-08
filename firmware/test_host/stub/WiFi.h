#pragma once
#include <Arduino.h>
#define WIFI_SCAN_RUNNING -1
#define WIFI_SCAN_FAILED  -2
#define WL_CONNECTED 3
enum wifi_mode_t { WIFI_OFF, WIFI_STA, WIFI_AP, WIFI_AP_STA };
enum wifi_auth_mode_t { WIFI_AUTH_OPEN, WIFI_AUTH_WPA2_PSK };
enum wifi_power_t { WIFI_POWER_19_5dBm = 78 };
class IPAddress {
 public:
  IPAddress() {}
  IPAddress(int, int, int, int) {}
  String toString() const { return String("192.168.4.1"); }
};
class WiFiClass {
 public:
  void persistent(bool) {}
  bool mode(wifi_mode_t) { return true; }
  void setSleep(bool) {}
  bool setTxPower(wifi_power_t) { return true; }
  bool setHostname(const char*) { return true; }
  int begin(const char*, const char*) { return 0; }
  int status() { return WL_CONNECTED; }
  bool disconnect(bool a = false, bool b = false) { (void)a; (void)b; return true; }
  bool softAP(const char*, const char*, int, int, int) { return true; }
  bool softAPConfig(IPAddress, IPAddress, IPAddress) { return true; }
  bool softAPdisconnect(bool) { return true; }
  IPAddress softAPIP() { return IPAddress(); }
  IPAddress localIP() { return IPAddress(); }
  int softAPgetStationNum() { return 0; }
  String SSID() { return String("net"); }
  String SSID(int) { return String("net"); }
  int RSSI() { return -50; }
  int RSSI(int) { return -50; }
  wifi_auth_mode_t encryptionType(int) { return WIFI_AUTH_WPA2_PSK; }
  int16_t scanNetworks(bool async = false) { (void)async; return WIFI_SCAN_RUNNING; }
  int16_t scanComplete() { return 0; }
  void scanDelete() {}
  void macAddress(uint8_t*) {}
};
extern WiFiClass WiFi;
