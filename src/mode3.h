#pragma once
// Mode 3: Kartu PARTY / QUOTE / LETTER dengan cache background + flowerFast + sprite peek temporer
#include <Arduino.h>
#include <string>
#include <vector>
#include "gfx.h"
#include "mode1.h"

namespace mode3 {

enum Type { PARTY, QUOTE, LETTER };
enum Phase { CLOSED, OPENING, OPEN };
struct Card { Type type; std::string title, body, from; };

static const Card DEFAULT_CARDS[3] = {
  {PARTY, "Happy Bday!", "Semoga sehat selalu & makin sukses ya", "F"},
  {QUOTE, "Untuk Kamu", "Tetap semangat ya hari ini!", ""},
  {LETTER, "Untuk Kamu",
   "Terima kasih sudah selalu menemani hari-hari baik maupun sulit. Semoga semua hal baik selalu menyertaimu.\n"
   "Kadang dunia terasa cepat dan melelahkan, tapi kamu sudah berjalan sejauh ini. Itu hebat. Istirahatlah kalau perlu, pelan-pelan juga tidak apa-apa.\n"
   "Semoga minggu ini ramah padamu, dan semoga ada hal-hal kecil yang bikin kamu tersenyum: kopi hangat, kabar baik, atau tawa dari orang tersayang.\n"
   "Kalau suatu hari kamu ragu, ingat bahwa ada yang bangga padamu dan selalu mendoakan yang terbaik. Sampai ketemu lagi di pesan berikutnya.",
   "F"}
};
static Card cards[3] = { DEFAULT_CARDS[0], DEFAULT_CARDS[1], DEFAULT_CARDS[2] };

struct St { Phase phase; uint32_t t0; int page, n, act; uint32_t actAt; };
static St st[3] = {{CLOSED,0,0,0,-1,0}, {CLOSED,0,0,0,-1,0}, {CLOSED,0,0,0,-1,0}};
static std::vector<std::string> letter;
static int slot = 0;
static int cachedCardKey = -1;
static const uint32_t DUR[3] = {2300, 2000, 1050};
static const uint16_t PCOL[4] = {C::TONGUE, C::SWEAT, C::STAR, C::EAR};

// Sprite temporer hanya saat animasi chibi mengintip di kartu QUOTE (~14,7 KB)
static constexpr int PEEK_W = 80, PEEK_H = 92;
static LGFX_Sprite peekBuf;
static bool peekReady = false;

inline void invalidateCardCache() { cachedCardKey = -1; }
inline void releasePeek() {
  if (peekReady) { peekBuf.deleteSprite(); peekReady = false; }
}
inline void closeAll() {
  for (auto &c : st) { c.phase = CLOSED; c.page = 0; c.act = -1; }
  releasePeek();
}
inline void nextCard() { slot = (slot + 1) % 3; closeAll(); }

inline std::vector<std::string> wrap(const std::string &text, int maxW, const lgfx::IFont *f) {
  canvas.setFont(f);
  std::vector<std::string> out;
  std::string ln, w;
  for (size_t i = 0; i <= text.size(); i++) {
    const char ch = i < text.size() ? text[i] : '\n';
    if (ch == '\r') continue;
    if (ch != ' ' && ch != '\n') { w += ch; continue; }
    const std::string t = ln.empty() ? w : ln + " " + w;
    if (!ln.empty() && canvas.textWidth(t.c_str()) > maxW) { out.push_back(ln); ln = w; }
    else ln = t;
    w.clear();
    if (ch == '\n') { out.push_back(ln); ln.clear(); }
  }
  return out;
}

inline void rebuildLetter(const Card &k) {
  letter = wrap(k.body, 104, &fonts::DejaVu9);
  if (!k.from.empty()) { letter.push_back(""); letter.push_back("- " + k.from); }
}

inline void setCard(int i, const std::string &title,
                    const std::string &body, const std::string &from) {
  if (i < 0 || i >= 3) return;
  cards[i].title = title;
  cards[i].body  = body;
  cards[i].from  = from;
  if (cards[i].type == LETTER) {
    rebuildLetter(cards[i]);
    st[i].page = 0;
  }
  invalidateCardCache();
}

inline void resetCards() {
  for (int i = 0; i < 3; i++) {
    cards[i] = DEFAULT_CARDS[i];
    st[i].page = 0;
    st[i].act = -1;
  }
  rebuildLetter(cards[2]);
  releasePeek();
  invalidateCardCache();
}

inline void petal(float x, float y, float rx, float ry, float rot, uint16_t col) {
  poly(ring(x, y, rx, ry, 10, rot), col);
}
inline int pageCount() {
  const int n = (letter.size() + 8) / 9;
  return n > 0 ? n : 1;
}

// ---------- Penggambar Dasar Kartu (dipakai sekali saat bake ke aux) ----------
inline void drawPartyStatic(const Card &k) {
  gBuf->fillScreen(C::BG);
  box(2, 2, 124, 156, 8, 1.5f, C::STAR, C::BG);
  line(8, 12, 120, 12, .5f, C::STAR);
  for (int i = 0; i < 12; i++) {
    const float u = (i + .5f) / 12, fx = 8 + u * 112, fy = 12 + 7 * sinf(3.14159f * fmodf(u * 2, 1));
    tri(fx - 4.5f, fy, fx + 4.5f, fy, fx, fy + 9, PCOL[i % 3]);
  }
  static const uint8_t D[8][3] = {{22,36,0},{104,40,0},{14,50,1},{112,56,1},{24,134,0},{100,132,0},{16,142,1},{110,146,1}};
  for (int i = 0; i < 8; i++)
    if (D[i][2] == 0) star(D[i][0], D[i][1], 4, PCOL[i % 3]);
    else heart(D[i][0], D[i][1], 3.5f, C::HEART);
  auto tl = wrap(k.title, 100, &fonts::DejaVu18);
  const int y0 = tl.size() > 1 ? 52 : 64;
  for (size_t i = 0; i < tl.size() && i < 2; i++)
    stext(tl[i].c_str(), CX, y0 + i * 20, &fonts::DejaVu18, C::CREAM);
  auto bl = wrap(k.body, 104, &fonts::DejaVu9);
  for (size_t i = 0; i < bl.size() && i < 4; i++)
    stext(bl[i].c_str(), CX, 98 + i * 12, &fonts::DejaVu9, C::CREAM);
  if (!k.from.empty()) stext(("- " + k.from).c_str(), CX, 142, &fonts::DejaVu9, C::CREAM);
}

inline void drawQuoteStatic(const Card &k) {
  gBuf->fillScreen(C::Q_BG);
  box(2, 2, 124, 156, 8, 1.5f, C::Q_FRAME, C::Q_BG);
  for (int i = 0; i < 2; i++) {
    const float x = 15 + i * 12;
    circle(x, 31, 4.5f, C::HIJAB_L);
    curve(x - 3, 31, x - 3, 22, x + 3, 19, 1.4f, C::HIJAB_L);
  }
  auto l = wrap(k.body, 110, &fonts::DejaVu12);
  for (size_t i = 0; i < l.size() && i < 3; i++)
    stext(l[i].c_str(), CX, 58 + i * 16, &fonts::DejaVu12, C::CREAM);
  if (!k.from.empty()) stext(("- " + k.from).c_str(), CX, 108, &fonts::DejaVu9, C::SAGE);
}

inline void drawLetterStatic(const Card &k, int page) {
  gBuf->fillScreen(C::BG);
  box(5, 5, 118, 150, 6, 1.5f, C::LINE, C::PAPER);
  stext(k.title.c_str(), 13, 17, &fonts::DejaVu12, C::LINE, textdatum_t::middle_left);
  heart(112, 16, 4.5f, C::WAX);
  gBuf->fillRect(12, 26, 104, 1, C::LINE);
  for (int i = 0; i < 9 && page * 9 + i < (int)letter.size(); i++)
    stext(letter[page * 9 + i].c_str(), 13, 39 + i * 23 / 2, &fonts::DejaVu9, C::LINE, textdatum_t::middle_left);
  char buf[16];
  snprintf(buf, sizeof(buf), "%d/%d", page + 1, pageCount());
  stext(buf, 116, 146, &fonts::DejaVu9, C::LINE, textdatum_t::middle_right);
}

inline void blitCard(const Card &k, int page) {
  const int key = (k.type == PARTY) ? (100 + slot)
                : (k.type == QUOTE) ? (200 + slot)
                                    : (300 + slot * 32 + page);
  if (aux.getBuffer()) {
    if (auxOwner != AUX_MODE3_CARD || cachedCardKey != key) {
      resetXform();
      withTarget(&aux, W, H, [&] {
        if (k.type == PARTY)      drawPartyStatic(k);
        else if (k.type == QUOTE) drawQuoteStatic(k);
        else                      drawLetterStatic(k, page);
      });
      auxOwner = AUX_MODE3_CARD;
      cachedCardKey = key;
    }
    blitAux();
  } else {
    if (k.type == PARTY)      drawPartyStatic(k);
    else if (k.type == QUOTE) drawQuoteStatic(k);
    else                      drawLetterStatic(k, page);
  }
}

// ---------- SLOT 0: PARTY ----------
inline void drawGift(float ang, float lidDy, float lidAng) {
  auto T = [&](const Path &p) { return rotp(p, 64, 128, ang); };
  auto L = [&](const Path &p) { return T(rotp(p, 64, 73, lidAng, 0, lidDy)); };
  poly(T(rectP(32.5f, 78.5f, 95.5f, 129.5f)), C::ENV_L);
  poly(T(rectP(34, 80, 94, 128)), C::GIFT);
  poly(T(rectP(60, 80, 68, 128)), C::TONGUE);
  poly(L(rectP(28.5f, 64.5f, 99.5f, 81)), C::ENV_L);
  poly(L(rectP(30, 66, 98, 80)), C::GIFT_L);
  poly(L(rectP(60, 66, 68, 80)), C::TONGUE);
  for (int s = -1; s <= 1; s += 2) {
    poly(L(ring(64 + s * 10, 61, 9.5f, 6, 10, s * .45f)), C::ENV_L);
    poly(L(ring(64 + s * 10, 61, 8, 4.7f, 10, s * .45f)), C::TONGUE);
  }
  poly(L(ring(64, 63, 4.5f, 4.5f, 10)), C::STAR);
}

inline void partyAct(uint32_t now, int kind, uint32_t t0) {
  const float t = since(t0, now) / 1000.0f;
  if (t > 2.9f) return;
  if (kind == 0) {
    for (int i = 0; i < 40; i++) {
      const float tt = t - rnd(i,5) * .5f;
      if (tt < 0) continue;
      const float y = -6 + (30 + rnd(i,2) * 34) * tt;
      if (y > 166) continue;
      const float x = rnd(i,1) * 128 + sinf(tt * 3 + rnd(i,3) * 6) * 7;
      const float ang = rnd(i,3) * 6 + tt * (4 + rnd(i,4) * 4);
      poly(rotp(rectP(x - 2, y - 1.2f, x + 2, y + 1.2f), x, y, ang), PCOL[i % 4]);
    }
  } else if (kind == 1) {
    const float tb = t / 1.8f;
    if (tb <= 1) {
      const float e = outCubic(tb);
      GA = clamp01(tb < .1f ? tb / .1f : (1 - tb) / .45f);
      for (int i = 0; i < 14; i++) {
        const float ang = i / 14.0f * 6.2831853f + (rnd(i,1) - .5f) * .3f;
        const float dist = (38 + rnd(i,2) * 34) * e;
        const float sz = (5 + rnd(i,3) * 3) * (.45f + .55f * outBack(clamp01(tb * 2.2f)));
        heart(CX + cosf(ang) * dist, 80 + sinf(ang) * dist, sz, C::HEART);
      }
    }
  } else if (kind == 2) {
    static const float B[3][3] = {{34,56,0},{96,48,.55f},{64,86,1.05f}};
    for (auto &b : B) {
      const float tb = (t - b[2]) / 1.2f;
      if (tb < 0 || tb > 1) continue;
      const float e = outCubic(tb), r = 30 * e;
      GA = clamp01((1 - tb) / .45f);
      for (int k = 0; k < 12; k++) {
        const int idx = k * 5;
        const float cx = fcos60(idx), cy = fsin60(idx);
        line(b[0] + cx*r*.72f, b[1] + cy*r*.72f, b[0] + cx*r, b[1] + cy*r, .6f, C::STAR);
        star(b[0] + cx * r, b[1] + cy * r, 2.5f * (1 - tb * .45f), C::STAR);
      }
      for (int k = 0; k < 6; k++) {
        const int idx = k * 10 + 4;
        circle(b[0] + fcos60(idx) * 15 * e, b[1] + fsin60(idx) * 15 * e, 1.4f, C::STAR);
      }
      if (tb < .16f) star(b[0], b[1], 8.5f * (1 - tb / .16f), C::STAR);
    }
  } else {
    for (int i = 0; i < 16; i++) {
      const float tt = t - rnd(i,1) * .6f;
      if (tt < 0) continue;
      const float y = -10 + tt * (46 + rnd(i,2) * 26);
      if (y > 168) continue;
      GA = clamp01(y < 14 ? y / 14 : (168 - y) / 36);
      const float x = rnd(i,3) * 112 + 8 + sinf(tt * 2.4f + i) * 8;
      flowerFast(x, y, 5.2f + rnd(i,4) * 2.4f, (int)((tt * 2.4f + i) * 9.55f), C::EAR);
    }
  }
  GA = 1;
}

inline void giftOpening(float ms, const Card &k) {
  if (ms >= 1500) blitCard(k, 0);
  else            canvas.fillScreen(C::BG);

  if (ms < 1620) {
    float ang = 0, dy = 0, la = 0;
    if (ms < 750) {
      const float u = ms / 750;
      ang = sinf(u * 18.84956f) * .1f * (1 - u * .25f);
    } else {
      const float u = clamp01((ms - 750) / 520);
      dy = -outBack(u) * 38; la = -.28f * easeS(u);
    }
    drawGift(ang, dy, la);
  }
  if (ms >= 1060) {
    const float tb = (ms - 1060) / 1200;
    for (int i = 0; i < 40; i++) {
      const float x = 64 + (rnd(i,1) - .5f) * 190 * tb;
      const float y = 84 - (68 + rnd(i,2) * 135) * tb + 135 * tb * tb;
      const uint16_t col = PCOL[i % 4];
      if (y < -10 || y > 170 || x < -10 || x > 138) continue;
      if (i % 4 == 0)      flowerFast(x, y, 3.6f + rnd(i,3) * 3.6f, (int)(tb * 43 + i * 7), col, C::CREAM);
      else if (i % 4 == 1) poly(rotp(rectP(x-2, y-1.2f, x+2, y+1.2f), x, y, tb * 6.5f + i), col);
      else if (i % 4 == 2) heart(x, y, 4.2f, C::HEART);
      else                 star(x, y, 3.5f, C::STAR);
    }
  }
  // Tirai 8x10 (80 bunga) pakai flowerFast integer LUT60 — super ringan!
  if (ms >= 1240) {
    for (int gx = 0; gx < 8; gx++) {
      const float fx = 8 + gx * 16;
      for (int gy = 0; gy < 10; gy++) {
        const int id = gx * 10 + gy;
        const float dl = rnd(id, 7) * 180;
        const float r = 11 * outBack(clamp01((ms - 1240 - dl) / 240));
        if (r < 0.7f) continue;
        const float f = (ms - 1660 - dl * .6f) / 420;
        const float dy = f > 0 ? 220 * f * f : 0;
        const float fy = 8 + gy * 16 + dy;
        if (fy - r <= H)
          flowerFast(fx, fy, r, (int)(rnd(id, 8) * 60), PCOL[(id + 2) % 4]);
      }
    }
  }
}

// ---------- SLOT 1: QUOTE ----------
inline void flowerScene(float m, float sway, bool petals) {
  const float hx = 64 + sway * 3, hy = 76;
  curve(64, 154, 72 + sway * 2, 122, hx, 92, 1.7f, C::SAGE);
  poly(ring(72, 124, 9, 4, 10, -.6f), C::SAGE_D);
  poly(ring(56, 110, 8, 3.6f, 10, .6f), C::SAGE_D);
  if (petals)
    for (int i = 0; i < 8; i++) {
      const float a = i * 0.785398f + sway * .08f;
      petal(hx + cosf(a) * 13 * m, hy + sinf(a) * 13 * m, 9.5f * m, 5.8f * m, a, i % 2 ? C::EAR : C::HIJAB_L);
    }
  circle(hx, hy, 6.5f * fminf(m, 1.25f), C::STAR);
}

inline void renderPeekFace() {
  mode1::drawBody(0.35f, 0.35f);
  mode1::drawBlush(false, 0);
  mode1::brows(mode1::BROW_Y + 1, mode1::BROW_Y - 1);
  for (int s = 0; s < 2; s++) {
    const float x = s ? mode1::EYE_RX : mode1::EYE_LX;
    curve(x - 9, mode1::EYE_Y + 2, x, mode1::EYE_Y - 5, x + 9, mode1::EYE_Y + 2, 1.4f, C::LINE);
  }
  const float my = mode1::MOUTH_Y;
  curve(54, my, CX, my + 5.5f, 73, my - 1, 1.1f, C::LINE);
  ellipse(70, my + 3.8f, 4.4f, 3.8f, C::LINE);
  ellipse(70, my + 3.5f, 3.1f, 2.6f, C::TONGUE);
  line(69.8f, my + 2, 70.2f, my + 4.2f, .45f, C::MOUTH);
}

inline void bakePeek() {
  if (!peekReady) {
    peekBuf.setColorDepth(16);
    if (peekBuf.createSprite(PEEK_W, PEEK_H) == nullptr) return;
    peekReady = true;
  }
  resetXform();
  ZM = 0.58f; PX = PEEK_W * 0.5f; PY = 71; OY = 0;
  withTarget(&peekBuf, PEEK_W, PEEK_H, [&] {
    peekBuf.fillScreen(PEEK_KEY);
    renderPeekFace();
  });
  resetXform();
}

inline void drawPeek(uint32_t now, float q) {
  auto sp = [](float u) { return 1 - expf(-6 * u) * cosf(12 * u); };
  const float top = q < .24f ? lerpf(172, 90, sp(q / .24f))
                  : q < .84f ? 90 + sinf(now / 170.0f) * 1.5f
                             : lerpf(90, 172, easeIn((q - .84f) / .16f));

  if (peekReady && peekBuf.getBuffer()) {
    peekBuf.pushSprite(&canvas, CX - PEEK_W / 2, lroundf(top), PEEK_KEY);
  } else {
    ZM = 0.58f; PX = CX; PY = top + 71; OY = 0;
    renderPeekFace();
    resetXform();
  }

  for (int i = 0; i < 10; i++) {
    const int side = i % 2 == 0 ? -1 : 1;
    const float tp = (q - rnd(i,1) * .18f) / (.34f + rnd(i,2) * .12f);
    if (tp < 0 || tp > 1) continue;
    const float x = (side < 0 ? 10 : 102) + rnd(i,3) * 16 + side * (6 + rnd(i,4) * 10) * tp;
    const float y = 160 - (78 + rnd(i,5) * 42) * tp + 52 * tp * tp;
    GA = clamp01(tp < .15f ? tp / .15f : 1 - (tp - .15f) / .85f);
    if (i < 6) flowerFast(x, y, 5.2f + rnd(i,6) * 2, (int)(rnd(i,7) * 60), C::EAR);
    else       petal(x, y, 4, 2.4f, rnd(i,7) * 6, C::HIJAB_L);
  }
  const float p = 2.6f + sinf(now / 120.0f);
  GA = clamp01((172 - top) / 70);
  star(20, top + 24, p + 1.5f, C::STAR);
  star(108, top + 18, p, C::STAR);
  GA = 1;
}

inline void flowerOpening(float ms, const Card &k) {
  if (ms >= 1200) blitCard(k, 0);
  else            canvas.fillScreen(C::Q_BG);

  if (ms < 1200) {
    const float m = ms < 540 ? 1 + .12f * sinf(ms / 540 * 3.14159f)
                  : ms < 1020 ? lerpf(1, 1.55f, outBack((ms - 540) / 480)) : 1.55f;
    flowerScene(m, 0, ms < 980);
  }
  for (int i = 0; i < 24; i++) {
    const float tb = (ms - (i < 6 ? 920 : 860 + rnd(i,1) * 420)) / 1350;
    if (tb < 0) continue;
    const float x0 = i < 6 ? 64 : rnd(i,2) * 70, y0 = i < 6 ? 76 : 100 + rnd(i,3) * 60;
    const float x = x0 + (125 + rnd(i,4) * 85) * tb, y = y0 - (105 + rnd(i,5) * 75) * tb + 35 * tb * tb;
    if (x > 145 || y < -20) continue;
    const float s = 5 + rnd(i,6) * 4;
    const uint16_t col[3] = {C::HIJAB_L, C::EAR, C::STAR};
    petal(x, y, s * 1.6f, s, tb * 4.5f + i, col[i % 3]);
  }
}

// ---------- SLOT 2: LETTER ----------
inline void drawEnv(float e, float sealR, float paperT, const char *label = nullptr) {
  canvas.fillScreen(C::BG);
  const float tip = 52 + 42 * cosf(3.14159f * e);
  const bool up = e > .5f;
  Path flap;
  flap.add(14, 52); flap.add(114, 52); flap.add(64, tip);
  if (up) poly(flap, C::PAPER_D);
  rectA(12, 50, 104, 74, C::LINE);
  rectA(14, 52, 100, 70, C::PAPER);
  line(14, 122, 64, 92, .7f, C::PAPER_D);
  line(114, 122, 64, 92, .7f, C::PAPER_D);
  if (paperT > 0) {
    const float u = easeS(paperT);
    const float x0 = lerpf(22, 5, u), y0 = lerpf(58, 5, u), x1 = lerpf(106, 123, u), y1 = lerpf(100, 155, u);
    box(x0 - 1.5f, y0 - 1.5f, x1 - x0 + 3, y1 - y0 + 3, 6, 1.5f, C::LINE, C::PAPER);
  } else if (!up) {
    poly(flap, C::PAPER_D);
    line(14, 52, 64, tip, .8f, C::LINE);
    line(114, 52, 64, tip, .8f, C::LINE);
    circle(64, tip, sealR, C::WAX);
    heart(64, tip - .8f, sealR * .5f, C::EAR);
  }
  if (label) stext(label, CX, 144, &fonts::DejaVu9, C::CREAM);
}

// ---------- Kontrol ----------
inline void click(uint32_t now) {
  St &c = st[slot];
  const Card &k = cards[slot];
  if (c.phase == CLOSED) {
    c.phase = OPENING; c.t0 = now; c.page = 0; c.act = -1;
    if (k.type == LETTER) {
      rebuildLetter(k);
      invalidateCardCache();
    }
    return;
  }
  if (c.phase == OPENING) return;
  if (k.type == PARTY) { c.act = c.n++ % 4; c.actAt = now; }
  else if (k.type == QUOTE) {
    c.act = 0; c.actAt = now;
    bakePeek();  // Pre-render sekali saat diklik
  } else if (++c.page >= pageCount()) c.phase = CLOSED;
}

inline void frame(uint32_t now) {
  const Card &k = cards[slot];
  St &c = st[slot];
  if (c.phase == OPENING && now - c.t0 >= DUR[k.type]) c.phase = OPEN;
  const float ms = since(c.t0, now);

  if (c.phase == CLOSED) {
    if (k.type == PARTY) {
      canvas.fillScreen(C::BG);
      drawGift(0, 0, 0);
      stext("Buka Kado!", CX, 144, &fonts::DejaVu9, C::CREAM);
    } else if (k.type == QUOTE) {
      canvas.fillScreen(C::Q_BG);
      flowerScene(1, sinf(now / 1100.0f), true);
      stext(k.title.c_str(), CX, 14, &fonts::DejaVu9, C::CREAM);
    } else drawEnv(0, 7, 0, "Buka Surat");
  } else if (c.phase == OPENING) {
    if (k.type == PARTY)      giftOpening(ms, k);
    else if (k.type == QUOTE) flowerOpening(ms, k);
    else if (ms < 300)        drawEnv(0, 7 + 3 * sinf(ms / 300 * 3.14159f), 0);
    else if (ms < 680)        drawEnv(clamp01((ms - 300) / 380), 7, 0);
    else                      drawEnv(1, 7, clamp01((ms - 620) / 430));
  } else if (k.type == PARTY) {
    blitCard(k, 0);
    if (c.act >= 0) partyAct(now, c.act, c.actAt);
  } else if (k.type == QUOTE) {
    blitCard(k, 0);
    if (c.act >= 0) {
      const float q = since(c.actAt, now) / 4000;
      if (q >= 0 && q < 1) drawPeek(now, q);
      else if (q >= 1) { c.act = -1; releasePeek(); }
    }
  } else {
    blitCard(k, c.page);
  }
}

}  // namespace mode3