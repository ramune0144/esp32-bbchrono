#pragma once
#include <stdint.h>
enum esp_mac_type_t { ESP_MAC_WIFI_STA };
inline int esp_read_mac(uint8_t* m, esp_mac_type_t) { for (int i = 0; i < 6; i++) m[i] = i; return 0; }
