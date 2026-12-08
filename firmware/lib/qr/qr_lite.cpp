#include "qr_lite.h"

#include <string.h>

namespace qrlite {
namespace {

struct VerInfo {
  int total_cw;
  int data_cw;
  int blocks;
};
const VerInfo VER[7] = {
  {0, 0, 0},
  {26,   19, 1},
  {44,   34, 1},
  {70,   55, 1},
  {100,  80, 1},
  {134, 108, 1},
  {172, 136, 2},
};

inline int eccPerBlock(int v) {
  return (VER[v].total_cw - VER[v].data_cw) / VER[v].blocks;
}

uint8_t gf_exp[512];
uint8_t gf_log[256];
bool    gf_ready = false;

void gfInit() {
  if (gf_ready) return;
  int x = 1;
  for (int i = 0; i < 255; i++) {
    gf_exp[i] = (uint8_t)x;
    gf_log[x] = (uint8_t)i;
    x <<= 1;
    if (x & 0x100) x ^= 0x11D;
  }
  for (int i = 255; i < 512; i++) gf_exp[i] = gf_exp[i - 255];
  gf_log[0] = 0;
  gf_ready = true;
}

inline uint8_t gfMul(uint8_t a, uint8_t b) {
  if (a == 0 || b == 0) return 0;
  return gf_exp[gf_log[a] + gf_log[b]];
}

void rsGenerator(int n, uint8_t* g) {
  memset(g, 0, n + 1);
  g[0] = 1;
  int deg = 0;
  for (int i = 0; i < n; i++) {
    for (int j = deg + 1; j > 0; j--) g[j] = (uint8_t)(g[j - 1] ^ gfMul(g[j], gf_exp[i]));
    g[0] = gfMul(g[0], gf_exp[i]);
    deg++;
  }
  for (int i = 0, j = n; i < j; i++, j--) { uint8_t t = g[i]; g[i] = g[j]; g[j] = t; }
}

void rsEncode(const uint8_t* data, int dlen, int nsym, uint8_t* out) {
  uint8_t gen[64];
  rsGenerator(nsym, gen);
  memset(out, 0, nsym);
  for (int i = 0; i < dlen; i++) {
    uint8_t factor = (uint8_t)(data[i] ^ out[0]);
    memmove(out, out + 1, nsym - 1);
    out[nsym - 1] = 0;
    if (factor) {
      for (int j = 0; j < nsym; j++) out[j] ^= gfMul(gen[j + 1], factor);
    }
  }
}

struct Grid {
  int size;
  uint8_t mod[MAX_SIZE * MAX_SIZE];
  uint8_t fn[MAX_SIZE * MAX_SIZE];

  void clear(int s) {
    size = s;
    memset(mod, 0, sizeof(mod));
    memset(fn, 0, sizeof(fn));
  }
  inline void set(int x, int y, int dark, int isFn) {
    mod[y * size + x] = (uint8_t)(dark ? 1 : 0);
    if (isFn) fn[y * size + x] = 1;
  }
  inline int get(int x, int y) const { return mod[y * size + x]; }
  inline int isFn(int x, int y) const { return fn[y * size + x]; }
};

void placeFinder(Grid& g, int ox, int oy) {
  for (int dy = -1; dy <= 7; dy++) {
    for (int dx = -1; dx <= 7; dx++) {
      int x = ox + dx, y = oy + dy;
      if (x < 0 || y < 0 || x >= g.size || y >= g.size) continue;
      int inRing = (dx >= 0 && dx <= 6 && dy >= 0 && dy <= 6);
      int dark = 0;
      if (inRing) {
        int d = dx == 0 || dx == 6 || dy == 0 || dy == 6;
        int core = (dx >= 2 && dx <= 4 && dy >= 2 && dy <= 4);
        dark = d || core;
      }
      g.set(x, y, dark, 1);
    }
  }
}

void placeAlignment(Grid& g, int cx, int cy) {
  for (int dy = -2; dy <= 2; dy++) {
    for (int dx = -2; dx <= 2; dx++) {
      int ring = (dx == -2 || dx == 2 || dy == -2 || dy == 2);
      int center = (dx == 0 && dy == 0);
      g.set(cx + dx, cy + dy, ring || center, 1);
    }
  }
}

void placeFunctionPatterns(Grid& g, int version) {
  int n = g.size;
  placeFinder(g, 0, 0);
  placeFinder(g, n - 7, 0);
  placeFinder(g, 0, n - 7);

  for (int i = 8; i < n - 8; i++) {
    g.set(i, 6, (i % 2) == 0, 1);
    g.set(6, i, (i % 2) == 0, 1);
  }
  if (version >= 2) {
    int c = 4 * version + 10;
    placeAlignment(g, c, c);
  }
  g.set(8, 4 * version + 9, 1, 1);

  for (int i = 0; i <= 8; i++) {
    if (i != 6) g.set(i, 8, 0, 1);
    if (i != 6) g.set(8, i, 0, 1);
  }
  for (int i = 0; i < 8; i++) g.set(n - 1 - i, 8, 0, 1);
  for (int i = 0; i < 7; i++) g.set(8, n - 1 - i, 0, 1);
}

inline bool maskBit(int m, int x, int y) {
  switch (m) {
    case 0: return ((y + x) % 2) == 0;
    case 1: return (y % 2) == 0;
    case 2: return (x % 3) == 0;
    case 3: return ((y + x) % 3) == 0;
    case 4: return (((y / 2) + (x / 3)) % 2) == 0;
    case 5: return (((y * x) % 2) + ((y * x) % 3)) == 0;
    case 6: return ((((y * x) % 2) + ((y * x) % 3)) % 2) == 0;
    default: return (((((y + x) % 2) + ((y * x) % 3)) % 2) == 0);
  }
}

int penalty(const Grid& g) {
  int n = g.size, score = 0;

  for (int pass = 0; pass < 2; pass++) {
    for (int a = 0; a < n; a++) {
      int run = 1, prev = -1;
      for (int b = 0; b < n; b++) {
        int v = pass == 0 ? g.get(b, a) : g.get(a, b);
        if (v == prev) {
          run++;
          if (run == 5) score += 3;
          else if (run > 5) score += 1;
        } else {
          prev = v; run = 1;
        }
      }
    }
  }
  for (int y = 0; y < n - 1; y++) {
    for (int x = 0; x < n - 1; x++) {
      int v = g.get(x, y);
      if (v == g.get(x + 1, y) && v == g.get(x, y + 1) && v == g.get(x + 1, y + 1)) score += 3;
    }
  }
  const int pat[7]  = {1, 0, 1, 1, 1, 0, 1};
  for (int pass = 0; pass < 2; pass++) {
    for (int a = 0; a < n; a++) {
      for (int b = 0; b + 6 < n; b++) {
        bool hit = true;
        for (int k = 0; k < 7; k++) {
          int v = pass == 0 ? g.get(b + k, a) : g.get(a, b + k);
          if (v != pat[k]) { hit = false; break; }
        }
        if (!hit) continue;
        bool before = true, after = true;
        for (int k = 1; k <= 4; k++) {
          int bx = b - k, ax = b + 6 + k;
          if (bx < 0) { before = false; }
          else {
            int v = pass == 0 ? g.get(bx, a) : g.get(a, bx);
            if (v != 0) before = false;
          }
          if (ax >= n) { after = false; }
          else {
            int v = pass == 0 ? g.get(ax, a) : g.get(a, ax);
            if (v != 0) after = false;
          }
        }
        if (before || after) score += 40;
      }
    }
  }
  int dark = 0;
  for (int i = 0; i < n * n; i++) dark += g.mod[i];
  int total = n * n;
  int k = 0;
  while (true) {
    int lo = (50 - 5 * (k + 1)) * total;
    int hi = (50 + 5 * (k + 1)) * total;
    if (dark * 100 < lo || dark * 100 > hi) k++;
    else break;
    if (k > 20) break;
  }
  score += 10 * k;
  return score;
}

uint32_t formatBits(int eccLevelBits, int mask) {
  uint32_t data = (uint32_t)((eccLevelBits << 3) | mask);
  uint32_t rem = data;
  for (int i = 0; i < 10; i++) rem = (rem << 1) ^ (((rem >> 9) & 1) * 0x537);
  uint32_t v = ((data << 10) | (rem & 0x3FF)) ^ 0x5412;
  return v & 0x7FFF;
}

void placeFormat(Grid& g, uint32_t fmt) {
  int n = g.size;
  auto put = [&](int x, int y, int bit) { g.mod[y * n + x] = (uint8_t)bit; };
  for (int i = 0; i <= 5; i++)  put(8, i, (fmt >> i) & 1);
  put(8, 7, (fmt >> 6) & 1);
  put(8, 8, (fmt >> 7) & 1);
  put(7, 8, (fmt >> 8) & 1);
  for (int i = 9; i < 15; i++)  put(14 - i, 8, (fmt >> i) & 1);
  for (int i = 0; i < 8; i++)   put(n - 1 - i, 8, (fmt >> i) & 1);
  for (int i = 8; i < 15; i++)  put(8, n - 15 + i, (fmt >> i) & 1);
  put(8, n - 8, 1);
}

}

bool encode(const uint8_t* data, size_t len, Qr& out) {
  gfInit();
  if (len > (size_t)MAX_BYTES) return false;

  int version = 0;
  for (int v = 1; v <= MAX_VERSION; v++) {
    int cap = (VER[v].data_cw * 8 - 12) / 8;
    if ((int)len <= cap) { version = v; break; }
  }
  if (!version) return false;

  const int data_cw = VER[version].data_cw;
  const int total_cw = VER[version].total_cw;
  const int blocks = VER[version].blocks;
  const int ecc_cw = eccPerBlock(version);

  uint8_t dcw[160];
  memset(dcw, 0, sizeof(dcw));
  int bitpos = 0;
  auto putBits = [&](uint32_t value, int nbits) {
    for (int i = nbits - 1; i >= 0; i--) {
      int bit = (value >> i) & 1;
      if (bit) dcw[bitpos >> 3] |= (uint8_t)(0x80 >> (bitpos & 7));
      bitpos++;
    }
  };
  putBits(0x4, 4);
  putBits((uint32_t)len, 8);
  for (size_t i = 0; i < len; i++) putBits(data[i], 8);
  int cap_bits = data_cw * 8;
  int term = cap_bits - bitpos; if (term > 4) term = 4;
  if (term > 0) putBits(0, term);
  while (bitpos % 8) putBits(0, 1);
  int bytepos = bitpos / 8;
  const uint8_t pad[2] = {0xEC, 0x11};
  for (int i = bytepos, k = 0; i < data_cw; i++, k++) dcw[i] = pad[k % 2];

  uint8_t ecc[2][64];
  int per = data_cw / blocks;
  for (int b = 0; b < blocks; b++) rsEncode(dcw + b * per, per, ecc_cw, ecc[b]);

  uint8_t cw[200];
  int ci = 0;
  for (int i = 0; i < per; i++)
    for (int b = 0; b < blocks; b++) cw[ci++] = dcw[b * per + i];
  for (int i = 0; i < ecc_cw; i++)
    for (int b = 0; b < blocks; b++) cw[ci++] = ecc[b][i];
  if (ci != total_cw) return false;

  static Grid g;
  g.clear(4 * version + 17);
  placeFunctionPatterns(g, version);

  int n = g.size;
  int bit = 0, totalBits = total_cw * 8;
  bool upward = true;
  for (int col = n - 1; col >= 1; col -= 2) {
    if (col == 6) col = 5;
    for (int i = 0; i < n; i++) {
      int y = upward ? (n - 1 - i) : i;
      for (int c = 0; c < 2; c++) {
        int x = col - c;
        if (g.isFn(x, y)) continue;
        int v = 0;
        if (bit < totalBits) v = (cw[bit >> 3] >> (7 - (bit & 7))) & 1;
        bit++;
        g.mod[y * n + x] = (uint8_t)v;
      }
    }
    upward = !upward;
  }

  int bestMask = 0, bestScore = 0;
  static Grid best, t;
  for (int m = 0; m < 8; m++) {
    t = g;
    for (int yy = 0; yy < n; yy++)
      for (int xx = 0; xx < n; xx++)
        if (!t.isFn(xx, yy) && maskBit(m, xx, yy)) t.mod[yy * n + xx] ^= 1;
    placeFormat(t, formatBits(0x1 , m));
    int s = penalty(t);
    if (m == 0 || s < bestScore) { bestScore = s; bestMask = m; best = t; }
  }

  out.version = version;
  out.size = n;
  out.mask = bestMask;
  memcpy(out.mod, best.mod, sizeof(out.mod));
  return true;
}

bool encode(const char* text, Qr& out) {
  return encode((const uint8_t*)text, strlen(text), out);
}

}
