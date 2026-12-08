#pragma once

#include <Arduino.h>

#include "config.h"

namespace net {

enum Mode : uint8_t { MODE_OFF = 0, MODE_STA, MODE_AP };

void begin();
void poll();

Mode        mode();
const char* modeName();
bool        staConnected();
String      ip();
String      ssid();
int         rssi();
int         apClients();
String      hostname();

void setStaCreds(const String& ssid, const String& pass);
void forgetSta();
void applyMode();

void startScan();
bool takeScanResult(String& json);

String bootSummary();

}
