#pragma once

#include <Arduino.h>

#include "config.h"
#include "measure.h"

namespace display {

void begin();
bool present();
void task(void*);

void onShot(const Shot& s);
void onReject(const char* why);
void onEvent(const char* line);

void setEnabled(bool on);
bool enabled();
void nextScreen();
String info();

}
