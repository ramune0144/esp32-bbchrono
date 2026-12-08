#pragma once

#include <Arduino.h>

#include "config.h"

enum GateId : uint8_t { GATE_A = 0, GATE_B = 1 };

enum RawFlags : uint8_t {
  RAW_OK            = 0,
  RAW_MISSED_SECOND = 1 << 0,
  RAW_NO_SHADOW1    = 1 << 1,
  RAW_NO_SHADOW2    = 1 << 2,
  RAW_STUCK         = 1 << 3,
};

struct RawEvent {
  uint8_t  first;
  uint8_t  flags;
  uint32_t dt_cycles;
  uint32_t sh1_cycles;
  uint32_t sh2_cycles;
  uint32_t t1_cycles;
  uint32_t t_ms;
  uint64_t t_us;
};

namespace gates {

void begin();
double cyclesPerUs();
bool   blockedLevel();
void   setBlockedLevel(bool high);
bool   autoDetectBlockedLevel();

void poll();
bool pop(RawEvent& ev);

bool isIdle();
void pause();
void resume();

bool gateBlockedNow(uint8_t g);
bool beamBlockedTooLong();
uint32_t errorCount();
uint32_t queueDrops();
uint32_t isrCount(uint8_t g);
bool     pinLevel(uint8_t g);

void probePulls(uint8_t g, bool& highWithPullup, bool& highWithPulldown);

void injectBegin();
int  injectRun(bool aFirst, double dt_us, double shadow_us, int count,
               double rate_hz, uint32_t* genDt, int genDtCap,
               double rise_us = 0.0);
void injectEnd();
double injectMaxLateUs();

bool adcMode();
void rxAvgBegin();
int  rxAvgCounts(uint8_t g);
int  rxMv(uint8_t g);
int  countsToMv(int counts);
void setLightRangeCounts(uint8_t g, int counts);
int  baselineCounts(uint8_t g);
int  thresholdCounts(uint8_t g);
int  lightRangeCounts(uint8_t g);
int  noiseCounts(uint8_t g);
uint32_t dmaOverflowCount();
uint32_t adcRestarts();
uint32_t rateWindows();
void traceBegin();
bool traceDone();
int  tracePos();
int  traceGet(uint8_t g, int i);
void shadowStats(uint8_t g, uint32_t& starts, uint32_t& emitted,
                 uint32_t& dropLong, uint32_t& dropNarrow);
bool     isPaused();
String   detState(uint8_t g);
double   sampleRateHz();
double   sampleStepUs();
int  lastShadow(uint8_t g, int* counts, int cap, int& baseCounts, double& stepUs,
                uint32_t* totalSamples = nullptr);
double secondGateTimeoutUs();

#ifdef CHRONO_HOST_TEST
void hostIsr(uint8_t gate);
#endif

}
