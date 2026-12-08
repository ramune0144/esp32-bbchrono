#include "measure.h"

#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>

#include "storage.h"

namespace measure {
namespace {

Shot     s_hist[HISTORY_SIZE];
int      s_count = 0;
int      s_head  = 0;
uint32_t s_total = 0;
uint32_t s_rejected = 0;

shotmath::Accum      s_acc;
shotmath::RofTracker s_rof;

SemaphoreHandle_t s_lock = nullptr;

struct Guard {
  Guard()  { if (s_lock) xSemaphoreTake(s_lock, portMAX_DELAY); }
  ~Guard() { if (s_lock) xSemaphoreGive(s_lock); }
};

}

void begin() {
  if (!s_lock) s_lock = xSemaphoreCreateMutex();
  clear();
}

shotmath::Params params() {
  Settings& st = storage::s();
  shotmath::Params p;
  p.gate_distance_mm = st.gate_distance_mm;
  p.bb_weight_g      = st.bb_weight_g;
  p.gate_offset_us   = st.gate_offset_us;
  p.min_dt_us        = MIN_DT_US;
  p.speed_min_mps    = st.speed_min_mps;
  p.speed_max_mps    = SPEED_MAX_MPS;
  p.shadow_frac      = SHADOW_MISMATCH_FRAC;
  p.bb_check         = st.bb_check;
  p.bb_shadow_mm     = BB_SHADOW_MM;
  p.rx_delay_us      = RX_DELAY_US;
  p.shadow_tol_lo    = SHADOW_TOL_LO;
  p.shadow_tol_hi    = SHADOW_TOL_HI;
  p.suspect_min_mps  = SUSPECT_MIN_MPS;
  return p;
}

bool process(const RawEvent& ev, Shot& out, shotmath::Reject& reject) {
  reject = shotmath::REJ_NONE;

  if (ev.flags & RAW_MISSED_SECOND) {
    reject = shotmath::REJ_MISSED_GATE;
    Guard g;
    s_rejected++;
    return false;
  }

  const double cpu = gates::cyclesPerUs();
  double dt_raw = ev.dt_cycles / cpu;
  double sh1 = (ev.flags & RAW_NO_SHADOW1) ? 0.0 : ev.sh1_cycles / cpu;
  double sh2 = (ev.flags & RAW_NO_SHADOW2) ? 0.0 : ev.sh2_cycles / cpu;

  bool dirAtoB = (ev.first == GATE_A);
  shotmath::Result r = shotmath::compute(dt_raw, dirAtoB, sh1, sh2, params());
  if (!r.ok()) {
    reject = r.reject;
    out.dt_us      = r.dt_us;
    out.mps        = r.mps;
    out.shadow1_us = sh1;
    out.shadow2_us = sh2;
    out.dirAtoB    = dirAtoB;
    Guard g;
    s_rejected++;
    return false;
  }

  Guard g;
  s_total++;
  s_acc.add(r.mps, r.joule);
  s_rof.add(ev.t_us, BURST_GAP_MAX_US);

  out.idx        = s_total;
  out.t_ms       = ev.t_ms;
  out.dirAtoB    = dirAtoB;
  out.dt_us      = r.dt_us;
  out.mps        = r.mps;
  out.fps        = r.fps;
  out.joule      = r.joule;
  out.shadow1_us = sh1;
  out.shadow2_us = sh2;
  out.suspect    = r.suspect || (ev.flags & RAW_STUCK) != 0;

  s_hist[s_head] = out;
  s_head = (s_head + 1) % HISTORY_SIZE;
  if (s_count < HISTORY_SIZE) s_count++;
  return true;
}

void clear() {
  Guard g;
  s_count = 0;
  s_head  = 0;
  s_total = 0;
  s_rejected = 0;
  s_acc.reset();
  s_rof.reset();
}

int count() { return s_count; }

const Shot& at(int i) {
  static Shot empty;
  if (i < 0 || i >= s_count) return empty;
  int start = (s_count == HISTORY_SIZE) ? s_head : 0;
  return s_hist[(start + i) % HISTORY_SIZE];
}

shotmath::Stats stats() { Guard g; return s_acc.stats(); }
double   rof()          { Guard g; return s_rof.rps(); }
uint32_t totalShots()   { return s_total; }
uint32_t rejectedCount(){ return s_rejected; }

String rejectDetail(shotmath::Reject r, const Shot& s) {
  String m = rejectName(r);
  if (r == shotmath::REJ_NOT_BB) {
    const double want = (s.mps > 0) ? 6.0 / s.mps * 1000.0 + RX_DELAY_US : 0.0;
    m += ": shadow " + String(s.shadow1_us, 0) + "/" + String(s.shadow2_us, 0) +
         " us but at " + String(s.mps, 2) + " m/s a BB should be near " + String(want, 0) + " us";
  } else if (r == shotmath::REJ_TOO_SLOW || r == shotmath::REJ_TOO_FAST) {
    m += ": " + String(s.mps, 2) + " m/s";
  }
  return m;
}

const char* rejectName(shotmath::Reject r) {
  switch (r) {
    case shotmath::REJ_NOISE:       return "noise (dt too short to be real)";
    case shotmath::REJ_TOO_SLOW:    return "slower than the accepted range";
    case shotmath::REJ_TOO_FAST:    return "faster than the accepted range";
    case shotmath::REJ_MISSED_GATE: return "second gate missed";
    case shotmath::REJ_NOT_BB:      return "object (not BB)";
    case shotmath::REJ_NONE:        return "ok";
    default:                        return "ok";
  }
}

}
