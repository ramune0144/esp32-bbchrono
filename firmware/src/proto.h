#pragma once

#include <Arduino.h>

#include "measure.h"

namespace proto {

enum Src : uint8_t { SRC_SERIAL = 0, SRC_WS = 1 };

String shotJson(const Shot& s);
String statusJson();
String configJson();
String historyJson();
String apInfoJson();
String okJson(const String& cmd);
String errJson(const String& cmd, const String& msg);
String eventJson(const String& name, const String& msg);

String handleCommand(const String& line, Src src);

bool takeRebootRequest();

bool takeCliRequest(String& line, Src& src);

String csvLine(const Shot& s);
String csvHeader();

}
