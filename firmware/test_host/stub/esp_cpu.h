#pragma once
#include <stdint.h>
extern uint32_t sim_cycles;
inline uint32_t esp_cpu_get_cycle_count() { return sim_cycles; }
