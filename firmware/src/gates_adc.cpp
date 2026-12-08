#include "gates.h"
#include "storage.h"

#if RX_ADC_MODE && !defined(CHRONO_HOST_TEST)

#include <esp_adc/adc_cali.h>
#include <esp_adc/adc_cali_scheme.h>
#include <esp_adc/adc_continuous.h>
#include <esp_timer.h>

namespace gates {
namespace {

struct ShadowEv {
  uint8_t  gate;
  uint64_t baseIdx;
  double   riseOff;
  double   dur_us;
  int32_t  depth;
  int32_t  base;
};

struct Det {
  int32_t  baseQ8   = 0;
  int32_t  noiseQ8  = 0;
  int32_t  range    = 0;
  int32_t  thr      = 0;
  bool     seeded   = false;
  uint32_t seedSum  = 0;
  int      seedN    = 0;
  bool     inShadow = false;
  bool     tooLong  = false;
  uint32_t blockMs  = 0;
  uint16_t head[SHADOW_HEAD_SAMPLES];
  uint16_t tail[SHADOW_TAIL_SAMPLES];
  uint32_t n = 0;
  uint32_t headN = 0;
  uint32_t tailN = 0, tailPos = 0;
  int      nAbove = 0;
  uint64_t bufStart = 0;
  int32_t  peak = 0;
  int32_t  baseAtStart = 0;
  uint16_t prev = 0;
  uint64_t prevIdx = 0;
  bool     havePrev = false;
  uint16_t last = 0;
  uint32_t shadows = 0;
  uint32_t starts  = 0;
  uint32_t dropLong = 0;
  uint32_t dropNarrow = 0;
  uint16_t shape[SHADOW_BUF_SAMPLES];
  int      shapeN = 0;
  uint32_t shapeTotal = 0;
  int32_t  shapeBase = 0;
};

enum PairState : uint8_t { PS_IDLE = 0, PS_WAIT = 1 };

adc_continuous_handle_t s_adc = nullptr;
adc_cali_handle_t       s_cali = nullptr;
bool                    s_caliOk = false;

Det      s_det[2];
PairState s_state = PS_IDLE;
ShadowEv  s_first{};
uint64_t  s_holdoffUntil = 0;
uint64_t  s_idx = 0;
uint32_t  s_errors = 0;
uint32_t  s_overflow = 0;
uint32_t  s_restarts = 0;
volatile bool s_paused = false;
volatile bool s_drain  = false;
double   s_timeoutUs = (double)SECOND_GATE_TIMEOUT_MIN_US;
uint32_t s_shadowMaxSamples = 1000;

bool      s_blockedHigh = true;

double   s_tickUs = 1e6 / (double)ADC_TOTAL_SPS;
uint64_t s_calIdx0 = 0;
int64_t  s_calT0   = 0;
bool     s_calArmed = false;
uint32_t s_calStartMs = RATE_CAL_START_MS;
uint32_t s_calWindows = 0;
double   s_rateHz = (double)ADC_TOTAL_SPS;

void calReset(uint32_t waitMs) {
  s_calArmed  = false;
  s_calStartMs = millis() + waitMs;
}

volatile uint32_t s_accSum[2] = {0, 0};
volatile uint32_t s_accN[2]   = {0, 0};

RawEvent s_q[16];
volatile uint8_t s_qh = 0, s_qt = 0;
volatile uint32_t s_qdrops = 0;

uint16_t s_trace[2][TRACE_SAMPLES];
volatile int  s_tracePos = TRACE_SAMPLES;

volatile bool s_sim = false;
uint32_t s_injMaxLate = 0;

inline int32_t thrEndOf(const Det& d) { return (d.thr * SHADOW_END_FRAC_PCT) / 100; }

void pushRaw(const RawEvent& ev) {
  const uint8_t nh = (uint8_t)((s_qh + 1) % 16);
  if (nh == s_qt) { s_qdrops++; return; }
  s_q[s_qh] = ev;
  s_qh = nh;
}

void pushError(uint8_t first, uint8_t flags) {
  RawEvent ev{};
  ev.first = first;
  ev.flags = flags;
  ev.t_us  = (uint64_t)esp_timer_get_time();
  pushRaw(ev);
  s_errors++;
}

double gapUs(const ShadowEv& a, const ShadowEv& b) {
  const double ia = (double)(int64_t)(a.baseIdx - b.baseIdx) + a.riseOff;
  return (ia - b.riseOff) * s_tickUs;
}

void onShadow(const ShadowEv& ev) {
  if (ev.baseIdx < s_holdoffUntil) return;

  if (s_state == PS_IDLE) {
    s_first = ev;
    s_state = PS_WAIT;
    return;
  }
  if (ev.gate == s_first.gate) {
    pushError(s_first.gate, RAW_MISSED_SECOND);
    s_first = ev;
    return;
  }
  const double dt = gapUs(ev, s_first);
  if (dt < MIN_DT_US) {
    s_state = PS_IDLE;
    s_errors++;
    return;
  }
  RawEvent out{};
  out.first     = s_first.gate;
  out.flags     = RAW_OK;
  out.dt_cycles = (uint32_t)(dt * CHRONO_TICKS_PER_US + 0.5);
  out.sh1_cycles = (uint32_t)(s_first.dur_us * CHRONO_TICKS_PER_US + 0.5);
  out.sh2_cycles = (uint32_t)(ev.dur_us * CHRONO_TICKS_PER_US + 0.5);
  out.t1_cycles  = (uint32_t)(s_first.baseIdx * s_tickUs * CHRONO_TICKS_PER_US);
  const uint64_t nowUs = (uint64_t)esp_timer_get_time();
  const uint64_t ageUs = (uint64_t)((double)(int64_t)(s_idx - s_first.baseIdx) * s_tickUs);
  out.t_us       = (nowUs > ageUs) ? (nowUs - ageUs) : nowUs;
  pushRaw(out);
  s_state = PS_IDLE;
  s_holdoffUntil = ev.baseIdx + (uint64_t)(HOLDOFF_US / s_tickUs);
}

inline void pushShadow(Det& d, uint16_t x) {
  if (d.headN < SHADOW_HEAD_SAMPLES) d.head[d.headN++] = x;
  d.tail[d.tailPos] = x;
  d.tailPos = (d.tailPos + 1) % SHADOW_TAIL_SAMPLES;
  if (d.tailN < SHADOW_TAIL_SAMPLES) d.tailN++;
  d.n++;
}

inline uint16_t tailAt(const Det& d, uint32_t k) {
  const uint32_t first = (d.tailPos + SHADOW_TAIL_SAMPLES - d.tailN) % SHADOW_TAIL_SAMPLES;
  return d.tail[(first + k) % SHADOW_TAIL_SAMPLES];
}

void emitShadow(uint8_t g, Det& d) {
  const int32_t depth = d.peak - d.baseAtStart;
  if (depth <= 0 || d.n < SHADOW_MIN_SAMPLES || d.headN < 2) return;

  double peakEst = (double)d.peak;
  if (d.n == d.headN) {
    uint32_t pk = 0;
    for (uint32_t k = 1; k < d.headN; k++) if (d.head[k] > d.head[pk]) pk = k;
    if (pk > 0 && pk + 1 < d.headN) {
      const double y0 = d.head[pk-1], y1 = d.head[pk], y2 = d.head[pk+1];
      const double den = y0 - 2.0 * y1 + y2;
      if (den < -1.0) {
        const double dx = 0.5 * (y0 - y2) / den;
        if (dx > -0.5 && dx < 0.5) {
          const double est = y1 - 0.25 * (y0 - y2) * dx;
          if (est > peakEst) peakEst = est;
        }
      }
    }
  }
  if (peakEst > (double)ADC_FULL_SCALE_COUNTS) peakEst = ADC_FULL_SCALE_COUNTS;

  const double target = (double)d.baseAtStart + 0.5 * (peakEst - (double)d.baseAtStart);

  uint32_t i = 1;
  while (i < d.headN && (double)d.head[i] < target) i++;
  if (i >= d.headN) return;
  {
    const double y0 = d.head[i - 1], y1 = d.head[i];
    const double fr = (y1 > y0) ? (target - y0) / (y1 - y0) : 0.0;
    const double riseIdxS = (double)(i - 1) + fr;

    const uint32_t tbase = d.n - d.tailN;
    int32_t k = (int32_t)d.tailN - 1;
    while (k > 0 && (double)tailAt(d, (uint32_t)k) < target) k--;
    double fallIdxS = (double)(tbase + (uint32_t)k);
    if ((uint32_t)k + 1 < d.tailN) {
      const double a = tailAt(d, (uint32_t)k), b = tailAt(d, (uint32_t)k + 1);
      fallIdxS += (a > b) ? (a - target) / (a - b) : 0.0;
    }
    if (fallIdxS <= riseIdxS) return;

    ShadowEv ev;
    ev.gate    = g;
    ev.baseIdx = d.bufStart;
    ev.riseOff = riseIdxS * 2.0;
    ev.dur_us  = (fallIdxS - riseIdxS) * 2.0 * s_tickUs;
    ev.depth   = depth;
    ev.base    = d.baseAtStart;

    d.shapeN    = (int)((d.headN > SHADOW_BUF_SAMPLES) ? SHADOW_BUF_SAMPLES : d.headN);
    d.shapeBase = d.baseAtStart;
    d.shapeTotal = d.n;
    for (int q = 0; q < d.shapeN; q++) d.shape[q] = d.head[q];
    d.shadows++;

    onShadow(ev);
  }
}

inline void feed(uint8_t g, uint16_t x, uint64_t idx) {
  Det& d = s_det[g];
  d.last = x;
  {
    const int tp = s_tracePos;
    if (tp < TRACE_SAMPLES) {
      s_trace[g][tp] = x;
      if (g == 1) s_tracePos = tp + 1;
    }
  }
  s_accSum[g] += x;
  s_accN[g]++;

  if (!d.seeded) {
    d.seedSum += x;
    d.seedN++;
    d.prev = x; d.prevIdx = idx; d.havePrev = true;
    if (d.seedN < BASE_SEED_SAMPLES) return;
    d.baseQ8  = (int32_t)(d.seedSum / (uint32_t)d.seedN) << 8;
    d.noiseQ8 = 2 << 8;
    d.seeded  = true;
    return;
  }

  const int32_t base = d.baseQ8 >> 8;

  if (!d.inShadow) {
    const int32_t sd   = ((d.noiseQ8 >> 8) * 5) >> 2;
    const int32_t thrN = sd * SHADOW_NOISE_K;
    const int32_t thrR = (d.range * SHADOW_START_FRAC_PCT) / 100;
    d.thr = (thrN > thrR) ? thrN : thrR;
    if (d.thr < SHADOW_THR_FLOOR_COUNTS) d.thr = SHADOW_THR_FLOOR_COUNTS;
    const int32_t thrCap = (d.range * SHADOW_THR_MAX_PCT) / 100;
    if (thrCap > 0 && d.thr > thrCap) d.thr = thrCap;

    if (s_paused) {
      d.prev = x; d.prevIdx = idx;
      return;
    }
    if (d.range >= LIGHT_RANGE_MIN_COUNTS && (int32_t)x > base + d.thr) {
      d.inShadow = true;
      d.tooLong  = false;
      d.n = 0; d.headN = 0; d.tailN = 0; d.tailPos = 0;
      d.nAbove = 1;
      d.peak = x;
      d.baseAtStart = base;
      d.blockMs = millis();
      d.starts++;
      if (d.havePrev && (idx - d.prevIdx) == 2) {
        d.bufStart = d.prevIdx;
        pushShadow(d, d.prev);
      } else {
        d.bufStart = idx;
      }
      pushShadow(d, x);
    } else {
      d.baseQ8 += (((int32_t)x << 8) - d.baseQ8) >> BASE_EMA_SHIFT;
      int32_t dev = (int32_t)x - base;
      if (dev < 0) dev = -dev;
      if (dev < (d.range >> 2)) d.noiseQ8 += ((dev << 8) - d.noiseQ8) >> NOISE_EMA_SHIFT;
      d.blockMs = 0;
    }
    d.prev = x; d.prevIdx = idx;
    return;
  }

  pushShadow(d, x);
  if (d.n > s_shadowMaxSamples) d.tooLong = true;
  if ((int32_t)x > d.peak) d.peak = x;
  if ((int32_t)x > d.baseAtStart + d.thr) d.nAbove++;

  if ((int32_t)x < d.baseAtStart + thrEndOf(d)) {
    d.inShadow = false;
    d.blockMs  = 0;
    const bool wide = d.nAbove >= SHADOW_MIN_ABOVE;
    const bool deep = (d.peak - d.baseAtStart) >= d.thr * SHADOW_DEEP_MULT;
    if (d.tooLong)            d.dropLong++;
    else if (!(wide || deep)) d.dropNarrow++;
    else                      emitShadow(g, d);
  }
  d.prev = x; d.prevIdx = idx;
}

void refreshLimits() {
  const double vmin = storage::s().speed_min_mps;
  const double dist = storage::s().gate_distance_mm;
  double t = (vmin > 0.0) ? (dist / vmin) * 1000.0 * 1.5
                          : (double)SECOND_GATE_TIMEOUT_MAX_US;
  if (t < (double)SECOND_GATE_TIMEOUT_MIN_US) t = (double)SECOND_GATE_TIMEOUT_MIN_US;
  if (t > (double)SECOND_GATE_TIMEOUT_MAX_US) t = (double)SECOND_GATE_TIMEOUT_MAX_US;
  s_timeoutUs = t;
  s_shadowMaxSamples = (uint32_t)((double)SHADOW_MAX_MS * 1000.0 / (s_tickUs * 2.0));
}

inline void checkTimeout() {
  if (s_state != PS_WAIT) return;
  const double age = ((double)(int64_t)(s_idx - s_first.baseIdx)) * s_tickUs;
  if (age > s_timeoutUs) {
    pushError(s_first.gate, RAW_MISSED_SECOND);
    s_state = PS_IDLE;
  }
}

void calibrateRate() {
  const int64_t now = esp_timer_get_time();
  if (!s_calArmed) {
    if (millis() < s_calStartMs) return;
    s_calArmed = true;
    s_calIdx0 = s_idx;
    s_calT0   = now;
    return;
  }
  const int64_t dtUs = now - s_calT0;
  if (dtUs < (int64_t)RATE_CAL_MIN_MS * 1000) return;
  const double rate = (double)(s_idx - s_calIdx0) * 1e6 / (double)dtUs;
  const double lo = ADC_TOTAL_SPS * (1.0 - RATE_CAL_TOL_FRAC);
  const double hi = ADC_TOTAL_SPS * (1.0 + RATE_CAL_TOL_FRAC);
  if (rate > lo && rate < hi) {
    s_rateHz = (s_calWindows == 0) ? rate : (s_rateHz * 0.75 + rate * 0.25);
    s_tickUs = 1e6 / s_rateHz;
    s_calWindows++;
  }
  calReset(0);
}

void adcTask(void*) {
  static uint8_t raw[ADC_READ_BYTES];
  int fails = 0;
  for (;;) {
    uint32_t got = 0;
    if (s_drain) {
      uint32_t junk = 0;
      while (adc_continuous_read(s_adc, raw, sizeof(raw), &junk, 0) == ESP_OK && junk) {}
      for (int g = 0; g < 2; g++) {
        s_det[g].inShadow = false;
        s_det[g].blockMs  = 0;
        s_det[g].seeded   = false;
        s_det[g].havePrev = false;
        s_det[g].seedSum  = 0;
        s_det[g].seedN    = 0;
      }
      s_drain = false;
      calReset(50);
      continue;
    }
    const esp_err_t r = adc_continuous_read(s_adc, raw, sizeof(raw), &got, 100);
    if (r == ESP_ERR_INVALID_STATE) s_overflow++;
    if (r != ESP_OK || got == 0) {
      if (++fails >= ADC_STALL_RETRIES) {
        fails = 0;
        s_restarts++;
        adc_continuous_stop(s_adc);
        adc_continuous_start(s_adc);
        for (int g = 0; g < 2; g++) s_det[g].seeded = false;
        calReset(50);
      }
      checkTimeout();
      continue;
    }
    fails = 0;
    refreshLimits();
    if (s_sim) continue;

    const uint32_t n = got / SOC_ADC_DIGI_RESULT_BYTES;
    const adc_digi_output_data_t* p = (const adc_digi_output_data_t*)raw;
    for (uint32_t k = 0; k < n; k++) {
      const uint32_t ch = p[k].type2.channel;
      if (ch == (uint32_t)PIN_RX_DIG_A)      feed(0, (uint16_t)p[k].type2.data, s_idx);
      else if (ch == (uint32_t)PIN_RX_DIG_B) feed(1, (uint16_t)p[k].type2.data, s_idx);
      s_idx++;
    }
    checkTimeout();
    calibrateRate();
  }
}

}

void begin() {
  adc_digi_pattern_config_t pat[2] = {};
  pat[0].atten = ADC_ATTEN_DB_12; pat[0].channel = (uint8_t)PIN_RX_DIG_A;
  pat[0].unit = ADC_UNIT_1;       pat[0].bit_width = 12;
  pat[1].atten = ADC_ATTEN_DB_12; pat[1].channel = (uint8_t)PIN_RX_DIG_B;
  pat[1].unit = ADC_UNIT_1;       pat[1].bit_width = 12;

  adc_continuous_handle_cfg_t hcfg = {};
  hcfg.max_store_buf_size = ADC_POOL_BYTES;
  hcfg.conv_frame_size    = ADC_FRAME_BYTES;
  if (adc_continuous_new_handle(&hcfg, &s_adc) != ESP_OK) return;

  adc_continuous_config_t ccfg = {};
  ccfg.pattern_num    = 2;
  ccfg.adc_pattern    = pat;
  ccfg.sample_freq_hz = ADC_TOTAL_SPS;
  ccfg.conv_mode      = ADC_CONV_SINGLE_UNIT_1;
  ccfg.format         = ADC_DIGI_OUTPUT_FORMAT_TYPE2;
  if (adc_continuous_config(s_adc, &ccfg) != ESP_OK) return;

  adc_cali_curve_fitting_config_t cal = {};
  cal.unit_id  = ADC_UNIT_1;
  cal.atten    = ADC_ATTEN_DB_12;
  cal.bitwidth = ADC_BITWIDTH_12;
  s_caliOk = (adc_cali_create_scheme_curve_fitting(&cal, &s_cali) == ESP_OK);

  adc_continuous_start(s_adc);
  refreshLimits();
  xTaskCreate(adcTask, "adc", 4096, nullptr, 7, nullptr);
}

double cyclesPerUs() { return CHRONO_TICKS_PER_US; }

bool blockedLevel() { return s_blockedHigh; }
void setBlockedLevel(bool high) { s_blockedHigh = high; }
bool autoDetectBlockedLevel() {
  s_blockedHigh = true;
  return true;
}

void poll() {  }

bool pop(RawEvent& ev) {
  if (s_qt == s_qh) return false;
  ev = s_q[s_qt];
  s_qt = (uint8_t)((s_qt + 1) % 16);
  ev.t_ms = (uint32_t)(ev.t_us / 1000ULL);
  return true;
}

bool isIdle() {
  return s_state == PS_IDLE && !s_det[0].inShadow && !s_det[1].inShadow;
}

void pause()  { s_paused = true; }
void resume() {
  s_drain = true;
  s_state = PS_IDLE;
  s_paused = false;
  for (int i = 0; i < 50 && s_drain; i++) delay(1);
}

bool gateBlockedNow(uint8_t g) {
  const Det& d = s_det[g & 1];
  return d.inShadow || ((int32_t)d.last > (d.baseQ8 >> 8) + d.thr);
}

bool beamBlockedTooLong() {
  for (int g = 0; g < 2; g++) {
    const Det& d = s_det[g];
    if (d.blockMs && (uint32_t)(millis() - d.blockMs) > STUCK_BLOCKED_MS) return true;
  }
  return false;
}

uint32_t errorCount() { return s_errors; }
uint32_t queueDrops() { return s_qdrops; }
uint32_t isrCount(uint8_t g) { return s_det[g & 1].shadows; }
bool pinLevel(uint8_t g) { return gateBlockedNow(g); }

void probePulls(uint8_t g, bool& highWithPullup, bool& highWithPulldown) {
  (void)g;
  highWithPullup = highWithPulldown = false;
}

bool adcMode() { return true; }

void rxAvgBegin() {
  for (int g = 0; g < 2; g++) { s_accSum[g] = 0; s_accN[g] = 0; }
}

int rxAvgCounts(uint8_t g) {
  const uint32_t n = s_accN[g & 1];
  if (!n) return s_det[g & 1].last;
  return (int)(s_accSum[g & 1] / n);
}

int countsToMv(int counts) {
  int mv = 0;
  if (s_caliOk && adc_cali_raw_to_voltage(s_cali, counts, &mv) == ESP_OK) return mv;
  return (int)((int64_t)counts * ADC_CEILING_MV / ADC_FULL_SCALE_COUNTS);
}

int rxMv(uint8_t g) { return countsToMv(s_det[g & 1].last); }

void setLightRangeCounts(uint8_t g, int counts) {
  s_det[g & 1].range = (counts > 0) ? counts : 0;
}

int baselineCounts(uint8_t g)   { return s_det[g & 1].baseQ8 >> 8; }
int thresholdCounts(uint8_t g)  { return s_det[g & 1].thr; }
int lightRangeCounts(uint8_t g) { return s_det[g & 1].range; }
int noiseCounts(uint8_t g)      { return s_det[g & 1].noiseQ8 >> 8; }
uint32_t dmaOverflowCount()     { return s_overflow; }
uint32_t adcRestarts()          { return s_restarts; }
uint32_t rateWindows()          { return s_calWindows; }
void traceBegin() { s_tracePos = 0; }
bool traceDone()  { return s_tracePos >= TRACE_SAMPLES; }
int  tracePos()   { return s_tracePos; }
int  traceGet(uint8_t g, int i) {
  if (i < 0 || i >= TRACE_SAMPLES) return 0;
  return s_trace[g & 1][i];
}

void shadowStats(uint8_t g, uint32_t& starts, uint32_t& emitted,
                 uint32_t& dropLong, uint32_t& dropNarrow) {
  const Det& d = s_det[g & 1];
  starts = d.starts; emitted = d.shadows;
  dropLong = d.dropLong; dropNarrow = d.dropNarrow;
}
bool     isPaused()             { return s_paused; }
String   detState(uint8_t g) {
  const Det& d = s_det[g & 1];
  return String("base=") + String(d.baseQ8 >> 8) + " thr=" + String(d.thr) +
         " range=" + String(d.range) + " last=" + String(d.last) +
         " inShadow=" + String(d.inShadow ? 1 : 0) +
         " seeded=" + String(d.seeded ? 1 : 0) +
         " paused=" + String(s_paused ? 1 : 0);
}
double   sampleRateHz()         { return s_rateHz; }
double   sampleStepUs()         { return s_tickUs * 2.0; }

int lastShadow(uint8_t g, int* counts, int cap, int& baseCounts, double& stepUs,
               uint32_t* totalSamples) {
  const Det& d = s_det[g & 1];
  baseCounts = d.shapeBase;
  stepUs     = s_tickUs * 2.0;
  if (totalSamples) *totalSamples = d.shapeTotal;
  const int n = (d.shapeN < cap) ? d.shapeN : cap;
  for (int i = 0; i < n; i++) counts[i] = d.shape[i];
  return n;
}
double secondGateTimeoutUs() { return s_timeoutUs; }

void injectBegin() {
  s_sim = true;
  calReset(500);
  delay(5);
  for (int g = 0; g < 2; g++) {
    Det& d = s_det[g];
    d.seeded = false;
    d.inShadow = false;
    d.havePrev = false;
    if (d.range < LIGHT_RANGE_MIN_COUNTS) d.range = 2000;
  }
  s_state = PS_IDLE;
  s_holdoffUntil = 0;
  s_injMaxLate = 0;
}

void injectEnd() {
  s_sim = false;
  calReset(500);
  delay(5);
  resume();
}

double injectMaxLateUs() { return 0.0; }

int injectRun(bool aFirst, double dt_us, double shadow_us, int count,
              double rate_hz, uint32_t* genDt, int genDtCap, double rise_us) {
  const double rise   = (rise_us > 0.0) ? rise_us : 10.0;
  const int32_t lit   = 600;
  const int32_t dep   = 1800;
  const int first     = aFirst ? 0 : 1;
  const double period = (rate_hz > 0) ? 1e6 / rate_hz : 25000.0;
  int made = 0;

  if (s_idx & 1ULL) { feed(1, (uint16_t)lit, s_idx); s_idx++; }

  for (int k = 0; k < (1 << BASE_EMA_SHIFT); k++) {
    feed(0, (uint16_t)lit, s_idx); s_idx++;
    feed(1, (uint16_t)lit, s_idx); s_idx++;
  }

  for (int shot = 0; shot < count; shot++) {
    const double tFirst  = (double)s_idx * s_tickUs + 200.0;
    const double tSecond = tFirst + dt_us;
    const double tEnd    = tSecond + shadow_us + rise + 300.0;
    const double tNext   = tFirst + period;

    while ((double)s_idx * s_tickUs < tEnd) {
      for (int side = 0; side < 2; side++) {
        const int g = side;
        const double ts = (double)s_idx * s_tickUs;
        const double tb = (g == first) ? tFirst : tSecond;
        const double u  = ts - tb;
        double v = 0.0;
        if (u >= 0.0 && u < rise)                           v = u / rise;
        else if (u >= rise && u < shadow_us)                v = 1.0;
        else if (u >= shadow_us && u < shadow_us + rise)    v = 1.0 - (u - shadow_us) / rise;
        feed((uint8_t)g, (uint16_t)(lit + (int32_t)(v * dep)), s_idx);
        s_idx++;
      }
      checkTimeout();
    }
    if (genDt && made < genDtCap) genDt[made] = (uint32_t)(dt_us * CHRONO_TICKS_PER_US + 0.5);
    made++;

    const int64_t rt0 = esp_timer_get_time();
    const double  st0 = (double)s_idx * s_tickUs;
    while ((double)s_idx * s_tickUs < tNext) {
      feed(0, (uint16_t)lit, s_idx); s_idx++;
      feed(1, (uint16_t)lit, s_idx); s_idx++;
      if ((s_idx & 0x1F) == 0) {
        const double sEl = (double)s_idx * s_tickUs - st0;
        while ((double)(esp_timer_get_time() - rt0) + 200.0 < sEl) delay(1);
      }
      checkTimeout();
    }
  }
  return made;
}

}

#endif
