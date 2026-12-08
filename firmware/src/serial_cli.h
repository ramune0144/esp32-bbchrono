#pragma once

#include <Arduino.h>

#include "measure.h"

namespace cli {

void begin();
void poll();
void onShot(const Shot& s);
void printBanner();
void printHelp();
void runLine(const String& line, String& buf);
void printQr(const String& payload);
bool jsonClientAttached();

}
