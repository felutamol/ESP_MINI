#pragma once
// Mode 1: Chibi dengan layer caching badan ke sprite aux (super ringan saat diam/kedip/napas)
#include <Arduino.h>
#include "config.h"
#include "gfx.h"

namespace mode1 {

constexpr uint32_t POP_MS = 380, BLINK_MS = 240, BREATH_MS = 2800, SWEAT_MS = 2400,
  FOLD_MS = 520, GAZE_MS = 260, SLEEP_BREATH_MS = 4500, WAKE_MS = 1400, BLINK_GAP_MS = 140;
constexpr float BROW_Y = 65, MOUTH_Y = 102, EYE_LX = 43, EYE_RX = 85, EYE_Y = 85;
constexpr uint32_t LONG_AGO = 0xFFF00000u;

struct Egg { float rx, top, mid, bot, t0, t1, b0, b1; };
static const Egg HEAD = {55, 20, 83, 132, .52f, .55f, .68f, .64f};
static const Egg FACE = {41, 38, 87, 123, .50f, .54f, .69f, .65f};
static const float EAR_OUT[7][4] = {{13,62,13,62},{8,44,10,44},{7,23,10,32},{13,14,20,29},
  {19,10,29,24},{35,19,42,26},{50,28,50,28}};
static const float EAR_IN[13][4] = {{15,20,20,32},{23,23,25,32},{30,33,31,36},
  {24,33,27,36},{27.5f,36.5f,30,38.5f},{22,38,25,39},{25,41,27.5f,41},{21.5f,41.5f,25,42},
  {17,49,18,49},{12,34,16,40},{18,43,20,45},{23,37,25,39},{20,28,23,35}};

struct Ear { uint32_t start; float amp; };
static Ear ears[2] = {{LONG_AGO, 1}, {LONG_AGO, 1}};
static float earRest = 0, breathPhase = 0;
static float cachedF0 = -1, cachedF1 = -1;
static int state = 0, target = 0;
static uint32_t popStart = LONG_AGO, blinkStart = LONG_AGO, blink2 = LONG_AGO;
static uint32_t nextBlink = 2000, nextTwitch = 2500, lastT = 0, wakeAt = 0, lastActivity = 0;
static bool autoSlept = false;
struct Gaze { float x, y, fx, fy, tx, ty; uint32_t start, next; };
static Gaze gaze = {0, 0, 0, 0, 0, 0, 0, 1200};

inline float randf(float a, float b) { return a + (b - a) * random(10000) / 10000.0f; }
inline void setEar(int i, uint32_t start, float amp) { ears[i] = {start, amp}; }

inline void egg(const Egg &E, uint16_t col, float o = 0) {
  const float rx = E.rx + o, top = E.top - o, mid = E.mid, bot = E.bot + o;
  const float ht = mid - top, hb = bot - mid;
  Path p;
  bez(p, {CX, top}, {CX + rx * E.t0, top}, {CX + rx, mid - ht * E.t1}, {CX + rx, mid}, 8);
  bez(p, {CX + rx, mid}, {CX + rx, mid + hb * E.b1}, {CX + rx * E.b0, bot}, {CX, bot}, 8);
  bez(p, {CX, bot}, {CX - rx * E.b0, bot}, {CX - rx, mid + hb * E.b1}, {CX - rx, mid}, 8);
  bez(p, {CX - rx, mid}, {CX - rx, mid - ht * E.t1}, {CX - rx * E.t0, top}, {CX, top}, 8);
  poly(p, col);
}
inline float earFold(const Ear &e, uint32_t now) {
  const float p = since(e.start, now) / FOLD_MS;
  if (p < 0 || p >= 1) return 0;
  float f;
  if (p < .25f) { const float u = 1 - p / .25f; f = 1 - u * u * u; }
  else if (p < .45f) f = 1;
  else f = 1 - outBack((p - .45f) / .55f);
  return f * e.amp;
}
inline V earPt(const float v[4], int i, float f) {
  const float x = lerpf(v[0], v[2], f);
  return {i ? W - x : x, lerpf(v[1], v[3], f)};
}
inline bool inside(V v, const Path &P) {
  bool c = false;
  for (int i = 0, j = P.n - 1; i < P.n; j = i++)
    if ((P.p[i].y > v.y) != (P.p[j].y > v.y) &&
        v.x < (P.p[j].x - P.p[i].x) * (v.y - P.p[i].y) / (P.p[j].y - P.p[i].y) + P.p[i].x)
      c = !c;
  return c;
}
inline void drawCrease(const Path &ear, int i) {
  const float rx = HEAD.rx + 1, top = HEAD.top - 1, ht = HEAD.mid - top;
  Path arc, hid;
  bez(arc, {CX, top}, {CX - rx * HEAD.t0, top}, {CX - rx, HEAD.mid - ht * HEAD.t1}, {CX - rx, HEAD.mid}, 24);
  for (int k = 0; k < arc.n; k++) {
    V v = arc.p[k];
    if (i) v.x = W - v.x;
    if (inside(v, ear)) hid.add(v);
  }
  for (int dir = 0; dir < 2; dir++) {
    float len = 0;
    for (int k = 1; k < hid.n && len < 6; k++) {
      const V a = hid.p[dir ? hid.n - k : k - 1], b = hid.p[dir ? hid.n - 1 - k : k];
      line(a.x, a.y, b.x, b.y, lerpf(1, .5f, len / 6), C::LINE);
      len += hypotf(b.x - a.x, b.y - a.y);
    }
  }
}

inline void drawBody(float f0, float f1) {
  const float fold[2] = {f0, f1};
  Path outer[2];
  for (int i = 0; i < 2; i++) {
    V q[7];
    for (int k = 0; k < 7; k++) q[k] = earPt(EAR_OUT[k], i, fold[i]);
    bez(outer[i], q[0], q[1], q[2], q[3], 8);
    bez(outer[i], q[3], q[4], q[5], q[6], 8);
  }
  ellipse(CX, 136, 41, 16, C::LINE);
  ellipse(CX, 136, 39, 14, C::HIJAB);
  for (auto &o : outer)
    for (int k = 1; k < o.n; k++) line(o.p[k-1].x, o.p[k-1].y, o.p[k].x, o.p[k].y, 2, C::LINE);
  egg(HEAD, C::LINE, 2);
  egg(HEAD, C::HIJAB_D);
  Egg inner = HEAD; inner.rx -= 1.5f; inner.bot -= 9;
  egg(inner, C::HIJAB);
  for (auto &o : outer) poly(o, C::HIJAB);

  for (int i = 0; i < 2; i++) {
    V q[13];
    for (int k = 0; k < 13; k++) q[k] = earPt(EAR_IN[k], i, fold[i]);
    Path edge;
    for (int k = 0; k <= 6; k++) {
      const float t = k / 6.0f, u = 1 - t;
      edge.add(u*u*q[0].x + 2*u*t*q[1].x + t*t*q[2].x, u*u*q[0].y + 2*u*t*q[1].y + t*t*q[2].y);
    }
#if FUR_TUFT
    for (int k = 3; k < 8; k++) edge.add(q[k]);
#endif
    edge.add(q[8]);
    Path a = edge;
    for (int k = 1; k < 6; k++) {
      const float t = k / 6.0f, u = 1 - t;
      a.add(u*u*q[8].x + 2*u*t*q[9].x + t*t*q[0].x, u*u*q[8].y + 2*u*t*q[9].y + t*t*q[0].y);
    }
    poly(a, C::EAR);
    Path b = edge;
    for (int k = 10; k < 13; k++) b.add(q[k]);
    poly(b, C::EAR_D);
    for (int k = 1; k < edge.n; k++)
      line(edge.p[k-1].x, edge.p[k-1].y, edge.p[k].x, edge.p[k].y, .8f, C::LINE);
    Path rim;
    bez(rim, earPt(EAR_OUT[3], i, fold[i]), earPt(EAR_OUT[4], i, fold[i]),
             earPt(EAR_OUT[5], i, fold[i]), earPt(EAR_OUT[6], i, fold[i]), 10);
    for (int k = 1; k < 7; k++)
      line(rim.p[k-1].x, rim.p[k-1].y + 1.6f, rim.p[k].x, rim.p[k].y + 1.6f, .7f, C::HIJAB_L);
    drawCrease(outer[i], i);
  }
  for (int s = -1; s <= 1; s += 2) {
    auto X = [s](float x) { return CX + s * (CX - x); };
    curve(X(28), 127, X(36), 137, X(48), 140, .9f, C::LINE);
  }
  curve(38, 142, 48, 147, 58, 144, .7f, C::HIJAB_D);
  curve(68, 146, 82, 145, 93, 138, .7f, C::HIJAB_D);
  egg(FACE, C::LINE, 2);
  egg(FACE, C::SKIN_D);
  Egg f = FACE; f.rx -= 1; f.top += 5; f.bot -= 3;
  egg(f, C::SKIN);
}

inline void blitBody(int dy, float sx, float sy) {
  uint16_t *dst = (uint16_t *)canvas.getBuffer();
  const uint16_t *src = (const uint16_t *)aux.getBuffer();
  const uint16_t bgSwap = __builtin_bswap16(C::BG);

  if (fabsf(sx - 1.0f) < 0.002f && fabsf(sy - 1.0f) < 0.002f) {
    if (dy == 0) {
      memcpy(dst, src, W * H * 2);
    } else if (dy > 0) {
      if (dy >= H) dy = H;
      for (int i = 0; i < dy * W; i++) dst[i] = bgSwap;
      if (dy < H) memcpy(dst + dy * W, src, (H - dy) * W * 2);
    } else {
      int s = -dy;
      if (s >= H) s = H;
      if (s < H) memcpy(dst, src + s * W, (H - s) * W * 2);
      for (int i = (H - s) * W; i < H * W; i++) dst[i] = bgSwap;
    }
    return;
  }

  int16_t colMap[W];
  const float invX = 1.0f / sx, invY = 1.0f / sy;
  for (int x = 0; x < W; x++) {
    int u = lroundf(CX + (x - CX) * invX);
    colMap[x] = (u >= 0 && u < W) ? u : -1;
  }
  for (int y = 0; y < H; y++) {
    int v = lroundf(130 + (y - 130) * invY) - dy;
    uint16_t *rowDst = dst + y * W;
    if (v < 0 || v >= H) {
      for (int x = 0; x < W; x++) rowDst[x] = bgSwap;
      continue;
    }
    const uint16_t *rowSrc = src + v * W;
    for (int x = 0; x < W; x++) {
      int u = colMap[x];
      rowDst[x] = (u >= 0) ? rowSrc[u] : bgSwap;
    }
  }
}

inline void drawBlush(bool excited, uint32_t now) {
  const float k = excited ? 1 + .07f * sinf(now / 260.0f) : 1;
  for (int s = 0; s < 2; s++) {
    const float x = s ? 94 : 34;
    ellipse(x, 102, 9 * k, 5.5f * k, C::BLUSH, .3f);
    ellipse(x, 102, 7 * k, 4 * k, C::BLUSH, .75f);
    if (excited)
      for (int d = -4; d <= 4; d += 4) line(x + d - 1, 104, x + d + 1, 100, .5f, C::BLUSH_L);
  }
}
inline void brows(float outerY, float innerY) {
  for (int s = -1; s <= 1; s += 2) {
    auto X = [s](float x) { return CX + s * (CX - x); };
    curve(X(37), outerY, X(43), (outerY + innerY) / 2 - 2.5f, X(49), innerY, 1, C::LINE);
  }
}
inline void shut(float x) { curve(x - 9, EYE_Y + 1, x, EYE_Y + 7, x + 9, EYE_Y + 1, 1.2f, C::LINE); }

inline void shinyEye(float x, float open, bool stars = false, float pulse = 1) {
  const float y = EYE_Y;
  if (open < .2f) return shut(x);
  ellipse(x, y, 11, 12.5f * open, C::WHITE);
  const float ix = x + gaze.x * (stars ? 2 : 2.5f), iy = y + gaze.y * 2 * fminf(1, open);
  ellipse(ix, iy + .5f, 8.5f, 10 * open, C::IRIS);
  ellipse(ix, iy + 5.5f * open, 6, 4 * open, C::IRIS_L);
  if (stars) {
    star(ix + .5f, iy, 8 * open * pulse, C::STAR);
    star(ix + 4.5f, iy + 5 * open, 3 * open, C::STAR);
    circle(ix - 4.5f, iy - 6 * open, 1.4f, C::WHITE);
  } else circle(ix - 3, iy - 5 * open, 2.8f, C::WHITE);
  curve(x - 11, y - 4 * open, x, y - 20 * open, x + 11, y - 4 * open, 1.4f, C::LINE);
}
inline void deadEye(float x, float open) {
  if (open < .2f) return shut(x);
  const float top = EYE_Y - 1 + 7 * (1 - open);
  clipped(top, 999, [&] {
    circle(x, EYE_Y - 1, 11.5f, C::LINE);
    circle(x, EYE_Y - 1, 10, C::WHITE);
    ellipse(x + gaze.x * 3.5f, EYE_Y - 1 + gaze.y * 2, 6, 8, C::PUPIL);
  });
  line(x - 12, top, x + 12, top, 1.4f, C::LINE);
}
inline void wideEye(float x, float open) {
  if (open < .2f) return shut(x);
  ellipse(x, EYE_Y, 11.5f, 12 * open, C::LINE);
  ellipse(x, EYE_Y, 10, 10.5f * open, C::WHITE);
  const float m = fminf(1, open);
  circle(x + gaze.x * 5.5f, EYE_Y + gaze.y * 5.5f * m, 3 * m, C::PUPIL);
}

inline void expression(int n, float open, uint32_t now) {
  switch (n) {
    case 0:
      brows(BROW_Y + 1, BROW_Y - 1);
      shinyEye(EYE_LX, open); shinyEye(EYE_RX, open);
      curve(55, MOUTH_Y - 1, 58, MOUTH_Y + 5, CX, MOUTH_Y, .9f, C::LINE);
      curve(CX, MOUTH_Y, 70, MOUTH_Y + 5, 73, MOUTH_Y - 1, .9f, C::LINE);
      break;
    case 1: {
      const float p = 1 + .12f * sinf(now / 160.0f);
      brows(BROW_Y - 1, BROW_Y - 3);
      shinyEye(EYE_LX, open, true, p); shinyEye(EYE_RX, open, true, p);
      clipped(MOUTH_Y - 3, 999, [] { ellipse(CX, MOUTH_Y - 2, 10, 14, C::LINE); });
      clipped(MOUTH_Y - 1, 999, [] { ellipse(CX, MOUTH_Y - 2, 8.5f, 12.5f, C::MOUTH); });
      ellipse(CX, MOUTH_Y + 7, 5.5f, 3, C::TONGUE);
      line(55, MOUTH_Y - 2, 73, MOUTH_Y - 2, .9f, C::LINE);
      break;
    }
    case 2: {
      brows(BROW_Y + 7, BROW_Y + 10);
      deadEye(EYE_LX, open); deadEye(EYE_RX, open);
      curve(56, 105, 62, 100, 68, 104, .9f, C::LINE);
      curve(70, 101, 66, 105, 70, 109, .9f, C::LINE);
      const float q = (now % SWEAT_MS) / (float)SWEAT_MS, y = lerpf(52, 72, q * q);
      auto drop = [y](float r, float h, uint16_t col) {
        tri(102, y - h, 102 - r * .9f, y + 1, 102 + r * .9f, y + 1, col);
        circle(102, y + 3, r, col);
      };
      drop(7, 11, C::SWEAT_D); drop(5.3f, 8, C::SWEAT);
      ellipse(100, y + 2, 1.4f, 2.4f, C::WHITE);
      break;
    }
    case 3:
      brows(BROW_Y, BROW_Y - 5);
      wideEye(EYE_LX, open); wideEye(EYE_RX, open);
      ellipse(CX, 108, 9.5f, 9, C::LINE);
      ellipse(CX, 108, 8, 7.5f, C::MOUTH);
      ellipse(CX, 112.5f, 5.5f, 2.8f, C::TONGUE);
      break;
    default:
      brows(BROW_Y + 3, BROW_Y + 2);
      shut(EYE_LX); shut(EYE_RX);
      curve(60, MOUTH_Y + 1, CX, MOUTH_Y + 4.5f, 68, MOUTH_Y + 1, .8f, C::LINE);
  }
}
inline void drawZzz(uint32_t now) {
  for (int i = 0; i < 3; i++) {
    const float t = fmodf(now / 3600.0f + i / 3.0f, 1), r = 2.2f + i * .7f + t * 1.2f;
    const float x = 112 + t * 8 + sinf(t * 7 + i) * 1.5f, y = 46 - t * 34;
    GA = sinf(3.14159f * t);
    line(x - r, y - r, x + r, y - r, .8f, C::ZZZ);
    line(x + r, y - r, x - r, y + r, .8f, C::ZZZ);
    line(x - r, y + r, x + r, y + r, .8f, C::ZZZ);
  }
  GA = 1;
}
inline void updateGaze(uint32_t now) {
  if ((int32_t)(now - gaze.next) >= 0) {
    gaze.fx = gaze.x; gaze.fy = gaze.y; gaze.start = now;
    const bool centered = gaze.tx == 0 && gaze.ty == 0;
    if (!centered && random(100) < 35) { gaze.tx = 0; gaze.ty = 0; }
    else {
      const int idx = random(8) * 60 / 8;  // 0, 7, 15, 22, 30, 37, 45, 52
      gaze.tx = fcos60(idx);
      gaze.ty = fsin60(idx);
    }
    gaze.next = now + (uint32_t)randf(900, 2400);
  }
  const float t = easeS(clamp01(since(gaze.start, now) / GAZE_MS));
  gaze.x = lerpf(gaze.fx, gaze.tx, t);
  gaze.y = lerpf(gaze.fy, gaze.ty, t);
}
inline void goTo(int n, uint32_t now) {
  if (n == target) return;
  autoSlept = false; wakeAt = 0; nextBlink = now + 1500;
  target = n; popStart = now;
  setEar(0, now, .55f); setEar(1, now, .55f);
  nextTwitch = now + (uint32_t)randf(2500, 5000);
}
inline void click(uint32_t now) {
  if (target == 4 && autoSlept) { goTo(3, now); wakeAt = now + WAKE_MS; }
  else goTo((target + 1) % 5, now);
}
inline float blinkCurve(float t) {
  if (t <= 0 || t >= 1) return 1;
  if (t < .4f) { const float u = t / .4f; return 1 - u * u; }
  return outBack((t - .4f) / .6f);
}

inline void frame(uint32_t now) {
  const float dt = lastT ? fminf(now - lastT, 100) : 16;
  lastT = now;
  if (wakeAt && (int32_t)(now - wakeAt) >= 0) { wakeAt = 0; if (target == 3) goTo(0, now); }
#if AUTO_SLEEP
  if (target != 4 && !wakeAt && now - lastActivity > SLEEP_IDLE_MS) { goTo(4, now); autoSlept = true; }
#endif
  const bool asleep = target == 4;
  earRest = lerpf(earRest, asleep ? .35f : 0, .08f);
  if ((int32_t)(now - nextTwitch) >= 0) {
    if (!asleep) {
      const int m = random(4), first = m % 2;
      setEar(first, now, 1);
      if (m > 1) setEar(1 - first, now + 170, 1);
    }
    nextTwitch = now + (uint32_t)randf(2500, 5000);
  }
  if (AUTO_BLINK && !asleep && (int32_t)(now - nextBlink) >= 0) {
    blinkStart = now;
    const bool dbl = random(100) < 20;
    blink2 = dbl ? now + BLINK_MS + BLINK_GAP_MS : LONG_AGO;
    nextBlink = now + (uint32_t)randf(2000, 4500) + (dbl ? BLINK_MS * 2 : 0);
  }

  const float p = clamp01(since(popStart, now) / POP_MS), s = 1 - outBack(p);
  const float sx = 1 + .035f * s, sy = 1 - .035f * s;
  if (p >= .4f) state = target;
  const float open = fmaxf(0, fminf(fminf(blinkCurve(since(blinkStart, now) / BLINK_MS),
                                          blinkCurve(since(blink2, now) / BLINK_MS)), blinkCurve(p)));
  if (!asleep) updateGaze(now);

  breathPhase = fmodf(breathPhase + dt / (asleep ? SLEEP_BREATH_MS : BREATH_MS) * 6.2831853f, 6.2831853f);
  const float oy = roundf(sinf(breathPhase) * 1.5f);

  const float f0 = earFold(ears[0], now) + earRest;
  const float f1 = earFold(ears[1], now) + earRest;

  if (aux.getBuffer()) {
    const bool needBake = (auxOwner != AUX_MODE1_BODY) ||
                          (fabsf(f0 - cachedF0) > 0.02f) ||
                          (fabsf(f1 - cachedF1) > 0.02f);
    if (needBake) {
      resetXform();
      withTarget(&aux, W, H, [&] {
        aux.fillScreen(C::BG);
        drawBody(f0, f1);
      });
      auxOwner = AUX_MODE1_BODY;
      cachedF0 = f0;
      cachedF1 = f1;
    }
    blitBody((int)oy, sx, sy);
  } else {
    canvas.fillScreen(C::BG);
    OY = oy; SX = sx; SY = sy;
    drawBody(f0, f1);
  }

  OY = oy; SX = sx; SY = sy;
  drawBlush(state == 1, now);
  expression(state, open, now);
  OY = 0; SX = SY = 1;

  if (state == 1) {
    star(117, 62, 6 + 2 * sinf(now / 180.0f), C::STAR);
    star(9, 126, 6 - 2 * sinf(now / 180.0f), C::STAR);
  }
  if (state == 4) drawZzz(now);
}

}  // namespace mode1