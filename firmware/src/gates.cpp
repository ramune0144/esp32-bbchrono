#include "gates.h"

#include "storage.h"

#if !RX_ADC_MODE || defined(CHRONO_HOST_TEST)

#ifndef CHRONO_HOST_TEST
#include <soc/systimer_reg.h>
#endif

#include <esp_cpu.h>
#include <esp_timer.h>
#include <driver/gpio.h>
#include <soc/gpio_reg.h>
#include <soc/soc.h>

namespace gates {
namespace {

enum State : uint8_t {
  ST_IDLE = 0,
  ST_WAIT_SECOND,
  ST_WAIT_CLEAR,
  ST_HOLDOFF,
};

volatile uint8_t  s_state  = ST_IDLE;
volatile uint8_t  s_first  = GATE_A;
volatile uint32_t s_t1 = 0, s_t1e = 0, s_t2 = 0, s_t2e = 0, s_tHold = 0;
volatile bool     s_t1eValid = false, s_t2eValid = false;
volatile bool     s_paused = false;
volatile uint32_t s_isrCount[2] = {0, 0};
volatile uint32_t s_errCount = 0;
volatile uint32_t s_dropCount = 0;

bool     s_blockedHigh = true;
uint32_t s_rxMask[2]   = {0, 0};
int      s_rxPin[2]    = {PIN_RX_DIG_A, PIN_RX_DIG_B};
double   s_cyclesPerUs = CHRONO_TICKS_PER_US;
uint32_t s_glitch      = (uint32_t)(GLITCH_US * CHRONO_TICKS_PER_US);

const uint8_t QLEN = 16;
RawEvent          s_q[QLEN];
volatile uint8_t  s_head = 0, s_tail = 0;

portMUX_TYPE s_mux = portMUX_INITIALIZER_UNLOCKED;

uint32_t s_blockedSince[2] = {0, 0};
bool     s_wasBlocked[2]   = {false, false};
bool     s_tooLong         = false;

#ifdef CHRONO_HOST_TEST
inline uint32_t cyclesNow() { return esp_cpu_get_cycle_count(); }
#else
inline uint32_t IRAM_ATTR cyclesNow() {
  REG_WRITE(SYSTIMER_UNIT0_OP_REG, SYSTIMER_TIMER_UNIT0_UPDATE);
  while (!(REG_READ(SYSTIMER_UNIT0_OP_REG) & SYSTIMER_TIMER_UNIT0_VALUE_VALID)) {  }
  return REG_READ(SYSTIMER_UNIT0_VALUE_LO_REG);
}
#endif

inline bool IRAM_ATTR isBlocked(uint32_t gpio_in, uint8_t g) {
  return (((gpio_in & s_rxMask[g]) != 0) == s_blockedHigh);
}

void IRAM_ATTR pushEvent(uint8_t first, uint8_t flags, uint32_t dt,
                         uint32_t sh1, uint32_t sh2, uint32_t t1) {
  uint8_t h = s_head;
  uint8_t nh = (uint8_t)((h + 1) % QLEN);
  if (nh == s_tail) { s_dropCount++; return; }
  RawEvent& e = s_q[h];
  e.first      = first;
  e.flags      = flags;
  e.dt_cycles  = dt;
  e.sh1_cycles = sh1;
  e.sh2_cycles = sh2;
  e.t1_cycles  = t1;
  e.t_ms       = 0;
  e.t_us       = 0;
  __sync_synchronize();
  s_head = nh;
}

void IRAM_ATTR gateIsr(void* arg) {
  uint32_t now = cyclesNow();
  uint32_t in  = REG_READ(GPIO_IN_REG);
  uint8_t  g   = (uint8_t)(uint32_t)arg;
  s_isrCount[g]++;
  if (s_paused) return;

  bool blocked = isBlocked(in, g);

  switch (s_state) {
    case ST_IDLE:
      if (blocked) {
#if FIXED_DIRECTION
        if (g != GATE_A) return;
#endif
        s_first     = g;
        s_t1        = now;
        s_t1eValid  = false;
        s_t2eValid  = false;
        s_state     = ST_WAIT_SECOND;
      }
      break;

    case ST_WAIT_SECOND:
      if (g == s_first) {
        if (!blocked && !s_t1eValid && (now - s_t1) >= s_glitch) {
          s_t1e = now; s_t1eValid = true;
        }
      } else if (blocked) {
        s_t2    = now;
        s_state = ST_WAIT_CLEAR;
      }
      break;

    case ST_WAIT_CLEAR:
      if (g == s_first) {
        if (!blocked && !s_t1eValid && (now - s_t1) >= s_glitch) {
          s_t1e = now; s_t1eValid = true;
        }
      } else {
        if (!blocked && !s_t2eValid && (now - s_t2) >= s_glitch) {
          s_t2e = now; s_t2eValid = true;
        }
      }
      if (s_t1eValid && s_t2eValid) {
        uint8_t flags = RAW_OK;
        pushEvent(s_first, flags, s_t2 - s_t1, s_t1e - s_t1, s_t2e - s_t2, s_t1);
        s_tHold = now;
        s_state = ST_HOLDOFF;
      }
      break;

    default:
      break;
  }
}

}

#ifdef CHRONO_HOST_TEST
void hostIsr(uint8_t gate) { gateIsr((void*)(uint32_t)gate); }
#endif

double cyclesPerUs()   { return s_cyclesPerUs; }
bool   blockedLevel()  { return s_blockedHigh; }
void   setBlockedLevel(bool high) { s_blockedHigh = high; }

bool autoDetectBlockedLevel() {
  uint32_t in = REG_READ(GPIO_IN_REG);
  bool litA = (in & s_rxMask[0]) != 0;
  bool litB = (in & s_rxMask[1]) != 0;
  if (litA != litB) return false;
  s_blockedHigh = !litA;
  return true;
}

void begin() {
  s_rxMask[0] = 1UL << PIN_RX_DIG_A;
  s_rxMask[1] = 1UL << PIN_RX_DIG_B;
  s_cyclesPerUs = CHRONO_TICKS_PER_US;

  gpio_config_t io = {};
  io.pin_bit_mask = s_rxMask[0] | s_rxMask[1];
  io.mode         = GPIO_MODE_INPUT;
  io.pull_up_en   = GPIO_PULLUP_ENABLE;
  io.pull_down_en = GPIO_PULLDOWN_DISABLE;
  io.intr_type    = GPIO_INTR_ANYEDGE;
  gpio_config(&io);

  esp_err_t e = gpio_install_isr_service(ESP_INTR_FLAG_IRAM | ESP_INTR_FLAG_LEVEL3);
  if (e != ESP_OK) e = gpio_install_isr_service(ESP_INTR_FLAG_IRAM);
  if (e != ESP_OK) e = gpio_install_isr_service(0);
  gpio_isr_handler_add((gpio_num_t)PIN_RX_DIG_A, gateIsr, (void*)(uint32_t)GATE_A);
  gpio_isr_handler_add((gpio_num_t)PIN_RX_DIG_B, gateIsr, (void*)(uint32_t)GATE_B);
}

bool isIdle() { return s_state == ST_IDLE; }

namespace {

inline void injSet(int idx, bool blocked) {
  const bool level = blocked ? s_blockedHigh : !s_blockedHigh;
  REG_WRITE(level ? GPIO_OUT_W1TS_REG : GPIO_OUT_W1TC_REG, s_rxMask[idx]);
}

uint32_t s_injMaxLate = 0;

inline void injWaitCpu(uint32_t target) {
  while ((int32_t)(esp_cpu_get_cycle_count() - target) < 0) {  }
}

inline void injWait(uint32_t target) {
  while ((int32_t)(cyclesNow() - target) < 0) {  }
}

}

double injectMaxLateUs() { return s_injMaxLate / s_cyclesPerUs; }

void injectBegin() {
  pause();
  gpio_set_direction((gpio_num_t)PIN_RX_DIG_A, GPIO_MODE_INPUT_OUTPUT);
  gpio_set_direction((gpio_num_t)PIN_RX_DIG_B, GPIO_MODE_INPUT_OUTPUT);
  injSet(0, false);
  injSet(1, false);
  delay(20);
  resume();
}

void injectEnd() {
  pause();
  gpio_set_direction((gpio_num_t)PIN_RX_DIG_A, GPIO_MODE_INPUT);
  gpio_set_direction((gpio_num_t)PIN_RX_DIG_B, GPIO_MODE_INPUT);
  delay(20);
  resume();
}

int injectRun(bool aFirst, double dt_us, double shadow_us, int count,
              double rate_hz, uint32_t* genDt, int genDtCap, double rise_us) {
  (void)rise_us;
  if (count < 1) return 0;
  const int first  = aFirst ? 0 : 1;
  const int second = aFirst ? 1 : 0;
  const double cpu = s_cyclesPerUs;
  const double cck = (double)getCpuFrequencyMhz();
  const uint32_t dtC  = (uint32_t)(dt_us * cck + 0.5);
  const uint32_t shC  = (uint32_t)(shadow_us * cck + 0.5);
  uint32_t gapC = (rate_hz > 0.0) ? (uint32_t)(cpu * 1000000.0 / rate_hz) : 0;
  if (gapC == 0) gapC = (uint32_t)(cpu * (dt_us + shadow_us + HOLDOFF_US + 1000.0));

  uint32_t ovh = 0;
  {
    const uint32_t c0 = esp_cpu_get_cycle_count();
    for (int k = 0; k < 16; k++) {
      injSet(second, false);
      (void)esp_cpu_get_cycle_count();
    }
    ovh = (esp_cpu_get_cycle_count() - c0) / 16;
    if (ovh > dtC / 2) ovh = 0;
  }

  int made = 0;
  s_injMaxLate = 0;
  uint32_t slot = cyclesNow() + (uint32_t)(cpu * 1000.0);
  for (int i = 0; i < count; i++) {
    const int32_t guard = (int32_t)(cpu * 2000.0);
    while ((int32_t)(slot - cyclesNow()) > guard) vTaskDelay(1);
    const int32_t late = -(int32_t)(slot - cyclesNow());
    if (late > (int32_t)s_injMaxLate) s_injMaxLate = (uint32_t)late;
    injWait(slot);
    const uint32_t tA = cyclesNow();
    injSet(first, true);
    const uint32_t cA = esp_cpu_get_cycle_count();
    injWaitCpu(cA + shC);
    injSet(first, false);
    injWaitCpu(cA + dtC - ovh);
    const uint32_t tB = cyclesNow();
    injSet(second, true);
    injWaitCpu(esp_cpu_get_cycle_count() + shC);
    injSet(second, false);
    if (genDt && made < genDtCap) genDt[made] = tB - tA;
    made++;
    slot += gapC;
  }
  return made;
}

void pause() {
  s_paused = true;
  gpio_intr_disable((gpio_num_t)PIN_RX_DIG_A);
  gpio_intr_disable((gpio_num_t)PIN_RX_DIG_B);
}

void resume() {
  portENTER_CRITICAL(&s_mux);
  s_state    = ST_IDLE;
  s_t1eValid = false;
  s_t2eValid = false;
  portEXIT_CRITICAL(&s_mux);
  gpio_intr_enable((gpio_num_t)PIN_RX_DIG_A);
  gpio_intr_enable((gpio_num_t)PIN_RX_DIG_B);
  s_paused = false;
}

bool gateBlockedNow(uint8_t g) {
  uint32_t in = REG_READ(GPIO_IN_REG);
  return (((in & s_rxMask[g & 1]) != 0) == s_blockedHigh);
}

bool     beamBlockedTooLong() { return s_tooLong; }
uint32_t errorCount()         { return s_errCount; }
uint32_t queueDrops()         { return s_dropCount; }
uint32_t isrCount(uint8_t g)  { return s_isrCount[g & 1]; }

bool pinLevel(uint8_t g) {
  return (REG_READ(GPIO_IN_REG) & s_rxMask[g & 1]) != 0;
}

void probePulls(uint8_t g, bool& highWithPullup, bool& highWithPulldown) {
  const gpio_num_t pin = (gpio_num_t)((g & 1) ? PIN_RX_DIG_B : PIN_RX_DIG_A);
  const bool wasPaused = s_paused;
  if (!wasPaused) pause();

  gpio_set_pull_mode(pin, GPIO_PULLUP_ONLY);
  delay(2);
  highWithPullup = pinLevel(g);
  gpio_set_pull_mode(pin, GPIO_PULLDOWN_ONLY);
  delay(2);
  highWithPulldown = pinLevel(g);
  gpio_set_pull_mode(pin, GPIO_PULLUP_ONLY);
  delay(2);

  if (!wasPaused) resume();
}

void poll() {
  const uint32_t now = cyclesNow();
  const uint32_t cpu = (uint32_t)(s_cyclesPerUs + 0.5);
  const uint32_t ms  = millis();

  bool anyTooLong = false;
  for (int g = 0; g < 2; g++) {
    bool b = gateBlockedNow((uint8_t)g);
    if (b && !s_wasBlocked[g]) s_blockedSince[g] = ms;
    s_wasBlocked[g] = b;
    if (b && (uint32_t)(ms - s_blockedSince[g]) > STUCK_BLOCKED_MS) anyTooLong = true;
  }
  s_tooLong = anyTooLong;

  uint8_t st = s_state;
  if (st == ST_WAIT_SECOND) {
    if ((uint32_t)(now - s_t1) > (uint32_t)(secondGateTimeoutUs() * cpu)) {
      portENTER_CRITICAL(&s_mux);
      if (s_state == ST_WAIT_SECOND) {
        if (!anyTooLong) s_errCount++;
        pushEvent(s_first, RAW_MISSED_SECOND, 0, 0, 0, s_t1);
        s_tHold = cyclesNow();
        s_state = ST_HOLDOFF;
      }
      portEXIT_CRITICAL(&s_mux);
    }
  } else if (st == ST_WAIT_CLEAR) {
    if ((uint32_t)(now - s_t1) > (uint32_t)STUCK_BLOCKED_MS * 1000UL * cpu) {
      portENTER_CRITICAL(&s_mux);
      if (s_state == ST_WAIT_CLEAR) {
        uint8_t flags = RAW_STUCK;
        if (!s_t1eValid) flags |= RAW_NO_SHADOW1;
        if (!s_t2eValid) flags |= RAW_NO_SHADOW2;
        pushEvent(s_first, flags, s_t2 - s_t1,
                  s_t1eValid ? (s_t1e - s_t1) : 0,
                  s_t2eValid ? (s_t2e - s_t2) : 0, s_t1);
        s_tHold = cyclesNow();
        s_state = ST_HOLDOFF;
      }
      portEXIT_CRITICAL(&s_mux);
    }
  } else if (st == ST_HOLDOFF) {
    bool clear = !gateBlockedNow(GATE_A) && !gateBlockedNow(GATE_B);
    if (clear && (uint32_t)(now - s_tHold) > HOLDOFF_US * cpu) {
      portENTER_CRITICAL(&s_mux);
      if (s_state == ST_HOLDOFF) {
        s_state    = ST_IDLE;
        s_t1eValid = false;
        s_t2eValid = false;
      }
      portEXIT_CRITICAL(&s_mux);
    }
  }
}

bool pop(RawEvent& ev) {
  if (s_tail == s_head) return false;
  ev = s_q[s_tail];
  __sync_synchronize();
  s_tail = (uint8_t)((s_tail + 1) % QLEN);

  uint32_t nowC  = cyclesNow();
  uint64_t nowUs = (uint64_t)esp_timer_get_time();
  uint32_t ageC  = nowC - ev.t1_cycles;
  uint64_t ageUs = (uint64_t)(ageC / s_cyclesPerUs);
  ev.t_us = (nowUs > ageUs) ? (nowUs - ageUs) : nowUs;
  ev.t_ms = (uint32_t)(ev.t_us / 1000ULL);
  return true;
}

bool adcMode() { return false; }
void rxAvgBegin() {}
int  rxAvgCounts(uint8_t g) {
#ifdef CHRONO_HOST_TEST
  (void)g; return 0;
#else
  uint32_t sum = 0;
  const int pin = (g & 1) ? PIN_RX_ANA_B : PIN_RX_ANA_A;
  for (int i = 0; i < ADC_SAMPLES; i++) sum += analogRead(pin);
  return (int)(sum / ADC_SAMPLES);
#endif
}
int countsToMv(int counts) {
  return (int)((int64_t)counts * ADC_CEILING_MV / ADC_FULL_SCALE_COUNTS);
}
int rxMv(uint8_t g) {
#ifdef CHRONO_HOST_TEST
  (void)g; return 0;
#else
  return analogReadMilliVolts((g & 1) ? PIN_RX_ANA_B : PIN_RX_ANA_A);
#endif
}
void setLightRangeCounts(uint8_t g, int counts) { (void)g; (void)counts; }
int  baselineCounts(uint8_t g)   { (void)g; return 0; }
int  thresholdCounts(uint8_t g)  { (void)g; return 0; }
int  lightRangeCounts(uint8_t g) { (void)g; return 0; }
int  noiseCounts(uint8_t g)      { (void)g; return 0; }
uint32_t dmaOverflowCount()      { return 0; }
uint32_t adcRestarts()           { return 0; }
uint32_t rateWindows()           { return 0; }
void traceBegin() {}
bool traceDone() { return true; }
int  tracePos()  { return 0; }
int  traceGet(uint8_t g, int i) { (void)g; (void)i; return 0; }

void shadowStats(uint8_t g, uint32_t& starts, uint32_t& emitted,
                 uint32_t& dropLong, uint32_t& dropNarrow) {
  (void)g;
  starts = emitted = dropLong = dropNarrow = 0;
}
bool     isPaused()              { return false; }
String   detState(uint8_t g)     { (void)g; return String("n/a"); }
double   sampleRateHz()          { return 0.0; }
double   sampleStepUs()          { return 0.0; }
double secondGateTimeoutUs() {
  const double vmin = storage::s().speed_min_mps;
  const double dist = storage::s().gate_distance_mm;
  double t = (vmin > 0.0) ? (dist / vmin) * 1000.0 * 1.5
                          : (double)SECOND_GATE_TIMEOUT_MAX_US;
  if (t < (double)SECOND_GATE_TIMEOUT_MIN_US) t = (double)SECOND_GATE_TIMEOUT_MIN_US;
  if (t > (double)SECOND_GATE_TIMEOUT_MAX_US) t = (double)SECOND_GATE_TIMEOUT_MAX_US;
  return t;
}

int lastShadow(uint8_t g, int* counts, int cap, int& baseCounts, double& stepUs,
               uint32_t* totalSamples) {
  if (totalSamples) *totalSamples = 0;
  (void)g; (void)counts; (void)cap;
  baseCounts = 0; stepUs = 0.0;
  return 0;
}

}

#endif
