#include "shotmath.h"

#include <math.h>

namespace shotmath {

double correctedDt(double dt_raw_us, bool dirAtoB, double offset_us) {
  return dt_raw_us + (dirAtoB ? offset_us : -offset_us);
}

double mpsFromDt(double gate_distance_mm, double dt_us) {
  if (dt_us <= 0) return 0;
  return gate_distance_mm * 1000.0 / dt_us;
}

double fpsFromMps(double mps) { return mps * MPS_TO_FPS; }

double jouleFromMps(double mps, double bb_weight_g) {
  return 0.5 * (bb_weight_g / 1000.0) * mps * mps;
}

double shadowChordFrac(double shadow_us, double mps, const Params& p) {
  if (shadow_us <= 0 || mps <= 0 || p.bb_shadow_mm <= 0) return 0.0;
  const double geom = shadow_us - p.rx_delay_us;
  if (geom <= 0) return 0.0;
  const double chord_mm = geom * 1e-3 * mps;
  return chord_mm / p.bb_shadow_mm;
}

bool looksLikeBB(double s1, double s2, double mps, const Params& p) {
  if (!p.bb_check) return true;
  const double f1 = shadowChordFrac(s1, mps, p);
  const double f2 = shadowChordFrac(s2, mps, p);
  if (f1 <= 0 || f2 <= 0) return false;
  return f1 >= p.shadow_tol_lo && f1 <= p.shadow_tol_hi &&
         f2 >= p.shadow_tol_lo && f2 <= p.shadow_tol_hi;
}

bool shadowSuspect(double s1, double s2, double frac) {
  if (s1 <= 0 || s2 <= 0) return true;
  double mean = 0.5 * (s1 + s2);
  if (mean <= 0) return true;
  return fabs(s1 - s2) / mean > frac;
}

Result compute(double dt_raw_us, bool dirAtoB,
               double shadow1_us, double shadow2_us,
               const Params& p) {
  Result r;
  r.dt_raw_us = dt_raw_us;
  if (dt_raw_us < p.min_dt_us) {
    r.reject = REJ_NOISE;
    return r;
  }
  r.dt_us = correctedDt(dt_raw_us, dirAtoB, p.gate_offset_us);
  if (r.dt_us <= 0) { r.reject = REJ_NOISE; return r; }

  r.mps   = mpsFromDt(p.gate_distance_mm, r.dt_us);
  r.fps   = fpsFromMps(r.mps);
  r.joule = jouleFromMps(r.mps, p.bb_weight_g);

  if (r.mps < p.speed_min_mps) { r.reject = REJ_TOO_SLOW; return r; }
  if (r.mps > p.speed_max_mps) { r.reject = REJ_TOO_FAST; return r; }

  if (!looksLikeBB(shadow1_us, shadow2_us, r.mps, p)) {
    r.reject = REJ_NOT_BB;
    return r;
  }

  if (r.mps >= p.suspect_min_mps)
    r.suspect = shadowSuspect(shadow1_us, shadow2_us, p.shadow_frac);
  return r;
}

void Accum::reset() {
  n = 0; sum = sumsq = sumj = 0; lo = hi = 0;
}

void Accum::add(double mps, double joule) {
  if (n == 0) { lo = hi = mps; }
  else { if (mps < lo) lo = mps; if (mps > hi) hi = mps; }
  n++;
  sum   += mps;
  sumsq += mps * mps;
  sumj  += joule;
}

Stats Accum::stats() const {
  Stats s;
  s.n = n;
  if (n == 0) return s;
  s.avg   = sum / n;
  s.min   = lo;
  s.max   = hi;
  s.es    = hi - lo;
  s.avg_j = sumj / n;
  if (n >= 2) {
    double var = (sumsq - sum * sum / n) / (n - 1);
    s.sd = var > 0 ? sqrt(var) : 0.0;
  }
  return s;
}

void RofTracker::reset() {
  ng_ = 0; head_ = 0; have_last_ = false; burst_n_ = 0;
  for (int i = 0; i < MAXG; i++) gaps_[i] = 0;
}

void RofTracker::add(uint64_t t_us, uint64_t burst_gap_us) {
  if (!have_last_) {
    have_last_ = true; last_ = t_us; burst_n_ = 1; ng_ = 0; head_ = 0;
    return;
  }
  uint64_t gap = (t_us > last_) ? (t_us - last_) : 0;
  last_ = t_us;
  if (gap == 0 || gap > burst_gap_us) {
    ng_ = 0; head_ = 0; burst_n_ = 1;
    return;
  }
  gaps_[head_] = (double)gap;
  head_ = (head_ + 1) % MAXG;
  if (ng_ < MAXG) ng_++;
  burst_n_++;
}

double RofTracker::rps() const {
  if (ng_ == 0) return 0;
  double sum = 0;
  for (int i = 0; i < ng_; i++) sum += gaps_[i];
  double mean_us = sum / ng_;
  if (mean_us <= 0) return 0;
  return 1e6 / mean_us;
}

}
