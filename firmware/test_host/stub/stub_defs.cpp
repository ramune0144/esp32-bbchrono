#include <Arduino.h>
#include <ESPmDNS.h>
#include <WiFi.h>

SerialStub Serial;
EspStub    ESP;
WiFiClass  WiFi;
MDNSClass  MDNS;

uint64_t sim_now_us = 1000000;
uint32_t sim_cycles = 160000000;
uint32_t sim_gpio_in = 0;
