#pragma once

#include <Arduino.h>

namespace web {

void begin();
void poll();
void broadcast(const String& payload);
int  clientCount();

}
