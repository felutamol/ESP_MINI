#pragma once
// Mesin gambar ringan: primitif integer native LovyanGFX + shared cache aux + fallback poly()
#include <LovyanGFX.hpp>
#include <math.h>
#include <string>

constexpr int W = 128, H = 160, CX = 64;
constexpr uint16_t PEEK_KEY = 0xF81F;  // Magenta transparan (tidak dipakai di palet Chibi)

static LGFX_Sprite canvas;
static LGFX_Sprite aux;                // Shared 128x160 cache: badan Chibi / foto JPG / kartu statis
static LGFX_Sprite *gBuf = &canvas;
static int gW = W, gH = H;

enum AuxOwner : uint8_t { AUX_NONE = 0, AUX_MODE1_BODY, AUX_MODE2_PHOTO, AUX_MODE3_CARD };
static AuxOwner auxOwner = AUX_NONE;

namespace C {
constexpr uint16_t BG=0x18E4, LINE=0x28A1, HIJAB=0xBBCA, HIJAB_D=0x92E7, HIJAB_L=0xE550,
  EAR=0xF513, EAR_D=0xD3CE, SKIN=0xFF19, SKIN_D=0xEDD3, BLUSH=0xF4D3, BLUSH_L=0xE3CF,
  WHITE=0xFFFF, IRIS=0x214A, IRIS_L=0x4A90, PUPIL=0x38C2, MOUTH=0xC2C9, TONGUE=0xEC0E,
  HEART=0xEAF0, STAR=0xF648, SWEAT=0x7E5E, SWEAT_D=0x2A8E, ZZZ=0xBE1E, ENV_L=0x5ACD,
  BLE=0x5D5E, CREAM=0xFF9C, GIFT=0x2946, GIFT_L=0x31A8, Q_BG=0x1924, Q_FRAME=0x5B4B,
  SAGE=0x7D11, SAGE_D=0x5BCC, PAPER=0xF75A, PAPER_D=0xE696, WAX=0x8800;
}

inline float clamp01(float v) { return v < 0 ? 0 : v > 1 ? 1 : v; }
inline float lerpf(float a, float b, float t) { return a + (b - a) * t; }
inline float easeS(float t) { return t * t * (3 - 2 * t); }
inline float outCubic(float t) { float u = 1 - t; return 1 - u * u * u; }
inline float outBack(float t) { float u = t - 1; return 1 + 2.70158f * u * u * u + 1.70158f * u * u; }
inline float easeIn(float t) { return t * t * (2.70158f * t - 1.70158f); }
inline float since(uint32_t t0, uint32_t now) { return (float)(int32_t)(now - t0); }
inline float rnd(int i, int k) {
  uint32_t x = (uint32_t)i * 374761393u + (uint32_t)k * 668265263u;
  x = (x ^ (x >> 13)) * 1274126177u;
  return ((x ^ (x >> 16)) & 0xFFFF) / 65536.0f;
}
inline uint16_t blend565(uint16_t fg, uint16_t bg, int a32) {
  const uint32_t f = (fg | ((uint32_t)fg << 16)) & 0x07E0F81F;
  const uint32_t b = (bg | ((uint32_t)bg << 16)) & 0x07E0F81F;
  const uint32_t r = ((((f - b) * a32) >> 5) + b) & 0x07E0F81F;
  return (uint16_t)(r | (r >> 16));
}

// LUT cos/sin 60 langkah (60 habis dibagi 3, 4, 5, 6, 10, 12)
inline const float* cosLut60() {
  static float t[60];
  static bool ready = false;
  if (!ready) {
    for (int i = 0; i < 60; i++) t[i] = cosf(i * 0.104719755f);
    ready = true;
  }
  return t;
}
inline float fcos60(int idx) { idx %= 60; if (idx < 0) idx += 60; return cosLut60()[idx]; }
inline float fsin60(int idx) { return fcos60(idx - 15); }

// ---------- Transformasi & Target Buffer ----------
static float GA = 1, OY = 0, SX = 1, SY = 1, ZM = 1, PX = 64, PY = 130;
static float clipLo = -999, clipHi = 999;
inline void resetXform() { GA = 1; OY = 0; SX = SY = ZM = 1; PX = CX; PY = 130; }
inline bool isClipped() { return clipLo > -900.0f || clipHi < 900.0f; }
inline float mapX(float x) { return PX + (x - CX) * SX * ZM; }
inline float mapY(float y) { return PY + (y + OY - 130) * SY * ZM; }

template <class F>
inline void withTarget(LGFX_Sprite *spr, int w, int h, F fn) {
  LGFX_Sprite *pBuf = gBuf;
  int pW = gW, pH = gH;
  gBuf = spr; gW = w; gH = h;
  fn();
  gBuf = pBuf; gW = pW; gH = pH;
}

inline void blitAux() {
  if (aux.getBuffer() && canvas.getBuffer())
    memcpy(canvas.getBuffer(), aux.getBuffer(), W * H * 2);
}

struct V { float x, y; };
struct Path {
  V p[64];
  int n = 0;
  void add(float x, float y) { if (n < 64) p[n++] = {x, y}; }
  void add(V v) { add(v.x, v.y); }
};

inline void span(int x, int y, int len, uint16_t col, int a32) {
  if (y < 0 || y >= gH || a32 <= 0) return;
  if (x < 0) { len += x; x = 0; }
  if (x + len > gW) len = gW - x;
  if (len <= 0) return;
  uint16_t *d = (uint16_t *)gBuf->getBuffer() + y * gW + x;
  if (a32 >= 32) {
    const uint16_t s = __builtin_bswap16(col);
    while (len--) *d++ = s;
  } else {
    while (len--) {
      *d = __builtin_bswap16(blend565(col, __builtin_bswap16(*d), a32));
      d++;
    }
  }
}
inline int alpha32(float alpha) { return (int)(clamp01(alpha * GA) * 32 + 0.5f); }
inline void rectA(int x, int y, int w, int h, uint16_t col, float alpha = 1) {
  const int a = alpha32(alpha);
  if (a <= 0) return;
  if (a >= 32 && !isClipped()) { gBuf->fillRect(x, y, w, h, col); return; }
  for (int j = 0; j < h; j++) span(x, y + j, w, col, a);
}

// Scanline fill fixed-point 1/64 px (dipakai untuk bentuk bezier, clip, atau alpha)
inline void poly(const Path &path, uint16_t col, float alpha = 1) {
  const int a = alpha32(alpha);
  if (a <= 0 || path.n < 3) return;
  int32_t px[64], py[64], mn = 1 << 30, mx = -(1 << 30);
  for (int i = 0; i < path.n; i++) {
    px[i] = lroundf(mapX(path.p[i].x) * 64);
    py[i] = lroundf(mapY(path.p[i].y) * 64);
    if (py[i] < mn) mn = py[i];
    if (py[i] > mx) mx = py[i];
  }
  const int32_t lo = (int32_t)(mapY(clipLo) * 64), hi = (int32_t)(mapY(clipHi) * 64);
  if (lo > mn) mn = lo;
  if (hi < mx) mx = hi;
  int y0 = mn >> 6, y1 = mx >> 6;
  if (y0 < 0) y0 = 0;
  if (y1 > gH - 1) y1 = gH - 1;
  for (int y = y0; y <= y1; y++) {
    const int32_t m = y * 64 + 32;
    if (m < lo || m > hi) continue;
    int32_t xs[20];
    int c = 0;
    for (int i = 0, j = path.n - 1; i < path.n; j = i++) {
      if ((py[i] <= m) == (py[j] <= m) || c >= 20) continue;
      const int32_t x = px[i] + (m - py[i]) * (px[j] - px[i]) / (py[j] - py[i]);
      int k = c++;
      while (k > 0 && xs[k - 1] > x) { xs[k] = xs[k - 1]; k--; }
      xs[k] = x;
    }
    for (int i = 0; i + 1 < c; i += 2) {
      const int xa = (xs[i] + 32) >> 6, xb = (xs[i + 1] + 32) >> 6;
      span(xa, y, xb - xa, col, a);
    }
  }
}

template <class F> void clipped(float lo, float hi, F fn) {
  clipLo = lo; clipHi = hi; fn(); clipLo = -999; clipHi = 999;
}

// ---------- Bentuk Dasar (jalur cepat integer native jika opak & unclipped) ----------
inline Path ring(float x, float y, float rx, float ry, int n = 10, float rot = 0) {
  static float tc[2][20], ts[2][20];
  static bool ready[2];
  const int k = (n >= 16) ? 0 : 1;
  const int vn = (k == 0) ? 20 : 10;
  if (!ready[k]) {
    for (int i = 0; i < vn; i++) {
      tc[k][i] = cosf(i * 6.2831853f / vn);
      ts[k][i] = sinf(i * 6.2831853f / vn);
    }
    ready[k] = true;
  }
  const float cr = (rot == 0) ? 1 : cosf(rot), sr = (rot == 0) ? 0 : sinf(rot);
  Path p;
  for (int i = 0; i < vn; i++) {
    const float u = rx * tc[k][i], v = ry * ts[k][i];
    p.add(x + u * cr - v * sr, y + u * sr + v * cr);
  }
  return p;
}

inline void ellipse(float x, float y, float rx, float ry, uint16_t col, float a = 1) {
  const int al = alpha32(a);
  if (al <= 0) return;
  if (al >= 32 && !isClipped()) {
    const float frx = rx * SX * ZM, fry = ry * SY * ZM;
    if (frx < 0.4f || fry < 0.4f) return;
    int irx = (int)lroundf(frx), iry = (int)lroundf(fry);
    if (irx < 1) irx = 1;
    if (iry < 1) iry = 1;
    if (irx == iry) gBuf->fillCircle(lroundf(mapX(x)), lroundf(mapY(y)), irx, col);
    else            gBuf->fillEllipse(lroundf(mapX(x)), lroundf(mapY(y)), irx, iry, col);
    return;
  }
  poly(ring(x, y, rx, ry, (rx > 6 || ry > 6) ? 20 : 10), col, a);
}

inline void circle(float x, float y, float r, uint16_t col) { ellipse(x, y, r, r, col); }

inline void tri(float x0, float y0, float x1, float y1, float x2, float y2, uint16_t col) {
  const int a = alpha32(1);
  if (a <= 0) return;
  if (a >= 32 && !isClipped()) {
    gBuf->fillTriangle(lroundf(mapX(x0)), lroundf(mapY(y0)),
                       lroundf(mapX(x1)), lroundf(mapY(y1)),
                       lroundf(mapX(x2)), lroundf(mapY(y2)), col);
    return;
  }
  Path p; p.add(x0, y0); p.add(x1, y1); p.add(x2, y2); poly(p, col);
}

inline void line(float x0, float y0, float x1, float y1, float r, uint16_t col) {
  const int a = alpha32(1);
  if (a <= 0) return;
  const float sx0 = mapX(x0), sy0 = mapY(y0);
  const float sx1 = mapX(x1), sy1 = mapY(y1);
  const float rr  = r * ZM * (SX + SY) * 0.5f;

  if (a >= 32 && !isClipped()) {
    const int ix0 = lroundf(sx0), iy0 = lroundf(sy0);
    const int ix1 = lroundf(sx1), iy1 = lroundf(sy1);
    if (rr <= 0.75f) { gBuf->drawLine(ix0, iy0, ix1, iy1, col); return; }
    const float dx = sx1 - sx0, dy = sy1 - sy0;
    const float len2 = dx * dx + dy * dy;
    int ir = (int)lroundf(rr); if (ir < 1) ir = 1;
    if (len2 < 0.25f) { gBuf->fillCircle(ix0, iy0, ir, col); return; }
    const float inv = rr / sqrtf(len2);
    const float nx = -dy * inv, ny = dx * inv;
    const int ax = lroundf(sx0 + nx), ay = lroundf(sy0 + ny);
    const int bx = lroundf(sx0 - nx), by = lroundf(sy0 - ny);
    const int cx = lroundf(sx1 - nx), cy = lroundf(sy1 - ny);
    const int ex = lroundf(sx1 + nx), ey = lroundf(sy1 + ny);
    gBuf->fillTriangle(ax, ay, bx, by, cx, cy, col);
    gBuf->fillTriangle(ax, ay, cx, cy, ex, ey, col);
    gBuf->fillCircle(ix0, iy0, ir, col);
    gBuf->fillCircle(ix1, iy1, ir, col);
    return;
  }

  // Fallback transparan/clipped: quad sederhana (4 titik, jauh lebih ringan dari 18 titik)
  float dx = x1 - x0, dy = y1 - y0;
  const float len = sqrtf(dx * dx + dy * dy);
  if (len < 1e-4f) { dx = 1; dy = 0; } else { dx /= len; dy /= len; }
  const float nx = -dy * r, ny = dx * r;
  Path p;
  p.add(x0 + nx, y0 + ny); p.add(x0 - nx, y0 - ny);
  p.add(x1 - nx, y1 - ny); p.add(x1 + nx, y1 + ny);
  poly(p, col);
}

inline void curve(float x0, float y0, float cx, float cy, float x1, float y1, float r, uint16_t col) {
  float px = x0, py = y0;
  for (int i = 1; i <= 6; i++) {  // 6 segmen halus di 128x160
    const float t = i / 6.0f, u = 1 - t;
    const float x = u * u * x0 + 2 * u * t * cx + t * t * x1;
    const float y = u * u * y0 + 2 * u * t * cy + t * t * y1;
    line(px, py, x, y, r, col);
    px = x; py = y;
  }
}

inline void star(float x, float y, float r, uint16_t col) {
  const int a = alpha32(1);
  if (a <= 0) return;
  if (a >= 32 && !isClipped()) {
    const float sx = mapX(x), sy = mapY(y), rr = r * ZM;
    if (rr < 1.2f) { gBuf->drawPixel(lroundf(sx), lroundf(sy), col); return; }
    const int cx = lroundf(sx), cy = lroundf(sy);
    const int ir = (int)lroundf(rr);
    const int iw = (int)lroundf(rr * 0.8f);
    int ik = (int)lroundf(rr * 0.22f); if (ik < 1) ik = 1;
    gBuf->fillTriangle(cx, cy - ir, cx - ik, cy, cx + ik, cy, col);
    gBuf->fillTriangle(cx, cy + ir, cx - ik, cy, cx + ik, cy, col);
    gBuf->fillTriangle(cx - iw, cy, cx, cy - ik, cx, cy + ik, col);
    gBuf->fillTriangle(cx + iw, cy, cx, cy - ik, cx, cy + ik, col);
    return;
  }
  const float k = r * .22f;
  Path p;
  p.add(x, y - r); p.add(x + k, y - k); p.add(x + r * .8f, y); p.add(x + k, y + k);
  p.add(x, y + r); p.add(x - k, y + k); p.add(x - r * .8f, y); p.add(x - k, y - k);
  poly(p, col);
}

inline void heart(float x, float y, float r, uint16_t col) {
  circle(x - r * .5f, y, r * .55f, col);
  circle(x + r * .5f, y, r * .55f, col);
  tri(x - r * 1.02f, y + r * .2f, x + r * 1.02f, y + r * .2f, x, y + r * 1.12f, col);
}

inline void flowerFast(float x, float y, float r, int rotIdx60, uint16_t c2, uint16_t center = C::STAR) {
  if (r < 0.7f) return;
  const int a = alpha32(1);
  if (a <= 0) return;
  if (a >= 32 && !isClipped()) {
    const float sx = mapX(x), sy = mapY(y), rr = r * ZM;
    int pr = (int)lroundf(rr * 0.44f); if (pr < 1) pr = 1;
    int cr = (int)lroundf(rr * 0.36f); if (cr < 1) cr = 1;
    const float dist = rr * 0.62f;
    for (int i = 0; i < 5; i++) {
      const int idx = rotIdx60 + i * 12;
      gBuf->fillCircle(lroundf(sx + fcos60(idx) * dist),
                       lroundf(sy + fsin60(idx) * dist), pr, c2);
    }
    gBuf->fillCircle(lroundf(sx), lroundf(sy), cr, center);
    return;
  }
  for (int i = 0; i < 5; i++) {
    const int idx = rotIdx60 + i * 12;
    ellipse(x + fcos60(idx) * r * 0.62f, y + fsin60(idx) * r * 0.62f,
            r * 0.44f, r * 0.44f, c2);
  }
  ellipse(x, y, r * 0.36f, r * 0.36f, center);
}

inline void bez(Path &out, V p0, V p1, V p2, V p3, int n = 8) {
  for (int i = 0; i <= n; i++) {
    const float t = (float)i / n, u = 1 - t;
    const float a = u * u * u, b = 3 * u * u * t, c = 3 * u * t * t, d = t * t * t;
    out.add(a * p0.x + b * p1.x + c * p2.x + d * p3.x, a * p0.y + b * p1.y + c * p2.y + d * p3.y);
  }
}
inline Path rectP(float x0, float y0, float x1, float y1) {
  Path p; p.add(x0, y0); p.add(x1, y0); p.add(x1, y1); p.add(x0, y1); return p;
}
inline Path rotp(const Path &in, float cx, float cy, float a, float dx = 0, float dy = 0) {
  const float c = cosf(a), s = sinf(a);
  Path p;
  for (int i = 0; i < in.n; i++) {
    const float u = in.p[i].x - cx, v = in.p[i].y - cy;
    p.add(cx + u * c - v * s + dx, cy + u * s + v * c + dy);
  }
  return p;
}
inline Path rrect(float x, float y, float w, float h, float r) {
  static const float c[6] = {1, .95106f, .80902f, .58779f, .30902f, 0};
  Path p;
  for (int i = 0; i < 6; i++) p.add(x + w - r + r * c[5 - i], y + r - r * c[i]);
  for (int i = 0; i < 6; i++) p.add(x + w - r + r * c[i], y + h - r + r * c[5 - i]);
  for (int i = 0; i < 6; i++) p.add(x + r - r * c[5 - i], y + h - r + r * c[i]);
  for (int i = 0; i < 6; i++) p.add(x + r - r * c[i], y + r - r * c[5 - i]);
  return p;
}
inline void box(float x, float y, float w, float h, float r, float th, uint16_t col, uint16_t bg) {
  if (alpha32(1) >= 32 && !isClipped() && SX == 1 && SY == 1 && ZM == 1 && OY == 0) {
    gBuf->fillRoundRect(lroundf(x), lroundf(y), lroundf(w), lroundf(h), lroundf(r), col);
    gBuf->fillRoundRect(lroundf(x + th), lroundf(y + th),
                        lroundf(w - 2 * th), lroundf(h - 2 * th),
                        lroundf(r - th), bg);
    return;
  }
  poly(rrect(x, y, w, h, r), col);
  poly(rrect(x + th, y + th, w - 2 * th, h - 2 * th, r - th), bg);
}
inline void stext(const char *s, int x, int y, const lgfx::IFont *f, uint16_t col,
                  textdatum_t d = textdatum_t::middle_center) {
  if (!s || !*s) return;
  gBuf->setFont(f);
  gBuf->setTextDatum(d);
  gBuf->setTextColor(col);
  gBuf->drawString(s, x, y);
}