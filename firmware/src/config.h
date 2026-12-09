#pragma once

#include <stdint.h>

#define FW_VERSION      "1.2.1"
#define PROTO_VERSION   1

#ifdef RX_MODE_COMPARATOR
  #define RX_ADC_MODE 0
#else
  #define RX_ADC_MODE 1
#endif

static const int PIN_IR_LED_A  = 5;
static const int PIN_IR_LED_B  = 6;
static const int PIN_RX_DIG_A  = 3;
static const int PIN_RX_DIG_B  = 4;
#if RX_ADC_MODE
static const int PIN_RX_ANA_A  = PIN_RX_DIG_A;
static const int PIN_RX_ANA_B  = PIN_RX_DIG_B;
#else
static const int PIN_RX_ANA_A  = 0;
static const int PIN_RX_ANA_B  = 1;
#endif
static const int PIN_STATUS_LED = 8;

static const int PIN_I2C_SDA = 7;
static const int PIN_I2C_SCL = 10;
#define I2C_HZ            400000UL
#define OLED_ADDR_A         0x3C
#define OLED_ADDR_B         0x3D
#define PIN_SCREEN_BTN           9
#define DISP_REFRESH_MS        500
static const bool STATUS_LED_ACTIVE_LOW = true;

#define DEF_GATE_DISTANCE_MM   60.00f
#define GATE_DISTANCE_MIN_MM   20.00f
#define GATE_DISTANCE_MAX_MM  150.00f
#define DEF_BB_WEIGHT_G         0.25f
#define BB_WEIGHT_MIN_G         0.10f
#define BB_WEIGHT_MAX_G         1.00f
#define DEF_GATE_OFFSET_US      0.0f
#define GATE_OFFSET_MAX_US     50.0f
#define DEF_UNIT_PRIMARY       "fps"
#define DEF_BLOCKED_LEVEL      "HIGH"
#define DEF_WIFI_MODE          "auto"
#define DEF_HOSTNAME           "chrono"

#define CPU_FREQ_MHZ               160
#define CHRONO_TICKS_PER_US        16.0
#define GLITCH_US                  8
#define SECOND_GATE_TIMEOUT_MIN_US   5000UL
#define SECOND_GATE_TIMEOUT_MAX_US 2000000UL
#define HOLDOFF_US                5000UL
#define STUCK_BLOCKED_MS           500
#define MIN_DT_US                   20.0
#define DEF_SPEED_MIN_MPS            5.0
#define SPEED_MIN_FLOOR_MPS          0.1
#define SPEED_MIN_CEIL_MPS          50.0
#define SPEED_MAX_MPS              300.0
#define SHADOW_MISMATCH_FRAC         0.40
#define BURST_GAP_MAX_US       500000UL
#define ROF_AVG_GAPS                 8

#define ADC_TOTAL_SPS            83333
#define ADC_FRAME_BYTES            256
#define ADC_POOL_BYTES            8192
#define ADC_READ_BYTES             256
#define RATE_CAL_START_MS         1500
#define RATE_CAL_MIN_MS           2000
#define RATE_CAL_TOL_FRAC          0.10
#define BASE_EMA_SHIFT              12
#define BASE_SEED_SAMPLES           64
#define NOISE_EMA_SHIFT             10
#define SHADOW_START_FRAC_PCT       15
#define SHADOW_NOISE_K               5
#define SHADOW_END_FRAC_PCT         50
#define BB_SHADOW_MM               7.0
#define RX_DELAY_US               18.0
#define SHADOW_TOL_LO             0.20
#define SHADOW_TOL_HI             1.80
#define SUSPECT_MIN_MPS            5.0
#define SHADOW_THR_FLOOR_COUNTS     40
#define SHADOW_THR_MAX_PCT          35
#define SHADOW_HEAD_SAMPLES         64
#define SHADOW_TAIL_SAMPLES         16
#define SHADOW_MAX_MS              400
#define SHADOW_BUF_SAMPLES  SHADOW_HEAD_SAMPLES
#define SHADOW_MIN_SAMPLES           2
#define SHADOW_MIN_ABOVE             2
#define SHADOW_DEEP_MULT             3
#define LIGHT_RANGE_MIN_COUNTS     300
#define ADC_FULL_SCALE_COUNTS     4095
#define TRACE_SAMPLES              512

#define HISTORY_SIZE               256

#define IR_PWM_FREQ            625000
#define IR_PWM_BITS                 6
#define DEF_IR_POWER              100
#define IR_POWER_MIN                2
#define LIT_MV_TARGET             700
#define IR_SETTLE_MS               600
#define SELFTEST_PERIOD_MS        2000
#define AMBIENT_LED_OFF_US         200
#define DARK_SETTLE_STEP_MS         1
#define DARK_SETTLE_EPS_COUNTS      8
#define DARK_SETTLE_CAP_TICK_US  20000
#define DARK_SETTLE_CAP_FULL_US  40000
#define DARK_RISE_MIN_COUNTS       150
#define SELFTEST_DARK_PERIOD_MS  10000
#define RX_SLOW_US                3000
#define ADC_PIPE_LAG_MS              3
#define ADC_STALL_RETRIES           20
#define ISR_REARM_DELAY_MS           1
#define ADC_SAMPLES                  8
#define SIGNAL_WEAK_MV            1000
#define LIT_MV_MIN                 300
#define LIT_MV_MAX                1500
#define AMBIENT_DARK_MIN_MV       3000
#define ADC_CEILING_MV            2450

#define STA_CONNECT_TIMEOUT_MS   10000
#define STA_RETRY_MIN_MS          5000
#define STA_RETRY_MAX_MS         30000
#define AP_RETRY_STA_MS          60000
#define AP_IP_OCTETS             192,168,4,1
#define AP_CHANNEL                   1
#define AP_MAX_CLIENTS               4

#define WS_KEEPALIVE_S               2
#define WS_ACK_TIMEOUT_MS         2500
#define WS_HB_MS                  1000
#define CLI_LINE_MAX               120
#define STATUS_PUSH_MS            1000

#define FACTORY_PASS_LEN            10
#define FACTORY_PASS_ALPHABET  "ABCDEFGHJKMNPQRSTUVWXYZ23456789"
#define AP_PASS_MIN_LEN              8
#define AP_PASS_MAX_LEN             63

#ifdef FIXED_DIRECTION_A_TO_B
  #define FIXED_DIRECTION 1
#else
  #define FIXED_DIRECTION 0
#endif
