#pragma once

#include <stddef.h>
#include <stdint.h>

namespace shotmath {

constexpr double MPS_TO_FPS = 3.28084;

enum Reject {
  REJ_NONE = 0,
  REJ_NOISE,
  REJ_TOO_SLOW,
  REJ_TOO_FAST,
  REJ_MISSED_GATE,
  REJ_NOT_BB,
};

struct Params {
  double gate_distance_mm = 60.0;
  double bb_weight_g      = 0.25;
  double gate_offset_us   = 0.0;
  double min_dt_us        = 20.0;
  double speed_min_mps    = 5.0;
  double speed_max_mps    = 300.0;
  double shadow_frac      = 0.40;

  bool   bb_check         = true;
  double bb_shadow_mm     = 7.0;
  double rx_delay_us      = 18.0;
  double shadow_tol_lo    = 0.20;
  double shadow_tol_hi    = 1.80;
  double suspect_min_mps  = 5.0;
};

struct Result {
  double dt_us   = 0;
  double dt_raw_us = 0;
  double mps     = 0;
  double fps     = 0;
  double joule   = 0;
  bool   suspect = false;
  Reject reject  = REJ_NONE;
  bool ok() const { return reject == REJ_NONE; }
};

double correctedDt(double dt_raw_us, bool dirAtoB, double offset_us);

double mpsFromDt(double gate_distance_mm, double dt_us);
double fpsFromMps(double mps);
double jouleFromMps(double mps, double bb_weight_g);

bool shadowSuspect(double shadow1_us, double shadow2_us, double frac);

double shadowChordFrac(double shadow_us, double mps, const Params& p);
bool looksLikeBB(double shadow1_us, double shadow2_us, double mps, const Params& p);

Result compute(double dt_raw_us, bool dirAtoB,
               double shadow1_us, double shadow2_us,
               const Params& p);

struct Stats {
  uint32_t n   = 0;
  double avg   = 0;
  double min   = 0;
  double max   = 0;
  double es    = 0;
  double sd    = 0;
  double avg_j = 0;
};

struct Accum {
  uint32_t n = 0;
  double sum = 0, sumsq = 0, sumj = 0;
  double lo = 0, hi = 0;

  void reset();
  void add(double mps, double joule);
  Stats stats() const;
};

class RofTracker {
 public:
  void reset();
  void add(uint64_t t_us, uint64_t burst_gap_us);
  double rps() const;
  uint32_t burstShots() const { return burst_n_; }

 private:
  static const int MAXG = 8;
  double gaps_[MAXG] = {0};
  int ng_ = 0, head_ = 0;
  uint64_t last_ = 0;
  bool have_last_ = false;
  uint32_t burst_n_ = 0;
};

}
