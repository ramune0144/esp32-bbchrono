#pragma once
#include <stdint.h>
extern uint32_t sim_gpio_in;

#define GPIO_OUT_W1TS_REG 0x3FF44008
#define GPIO_OUT_W1TC_REG 0x3FF4400C

#define REG_READ(x) (sim_gpio_in)
#define REG_WRITE(reg, val)                                   \
  do {                                                        \
    if ((reg) == GPIO_OUT_W1TS_REG)      sim_gpio_in |=  (uint32_t)(val); \
    else if ((reg) == GPIO_OUT_W1TC_REG) sim_gpio_in &= ~(uint32_t)(val); \
  } while (0)
