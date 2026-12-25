#pragma once
// Mode 2: 5 foto JPG 128x160 dari LittleFS (/p0.jpg ... /p4.jpg) + placeholder simple
#include <Arduino.h>
#include "gfx.h"
#ifdef ARDUINO_ARCH_ESP32
#include <LittleFS.h>
#endif

namespace mode2 {

static int slot = 0, cached = -1, directCached = -1;
static uint32_t shownAt = 0;

inline void placeholder(int i) {
  gBuf->fillScreen(C::BG);
  gBuf->drawRoundRect(8, 8, W - 16, H - 16, 8, C::Q_FRAME);
  gBuf->drawFastHLine(28, 108, W - 56, C::Q_FRAME);

  char buf[24];
  snprintf(buf, sizeof(buf), "%d", i);
  stext(buf, CX, 70, &fonts::DejaVu56, C::CREAM);

  snprintf(buf, sizeof(buf), "SLOT %d", i);
  stext(buf, CX, 122, &fonts::DejaVu9, C::SAGE);

  snprintf(buf, sizeof(buf), "/p%d.jpg kosong", i);
  stext(buf, CX, 136, &fonts::DejaVu9, C::ZZZ);
}

inline void loadToActive(int i) {
  gBuf->fillScreen(C::BG);
  bool ok = false;
#ifdef ARDUINO_ARCH_ESP32
  char path[12];
  snprintf(path, sizeof(path), "/p%d.jpg", i);
  if (LittleFS.exists(path)) ok = gBuf->drawJpgFile(LittleFS, path, 0, 0);
#endif
  if (!ok) placeholder(i);
}

inline void setSlot(int n, uint32_t now) { slot = n; shownAt = now; }
inline void enter(uint32_t now) { shownAt = now; cached = -1; directCached = -1; }
inline void leave() { cached = -1; directCached = -1; }

inline void frame(uint32_t now) {
  if (aux.getBuffer()) {
    if (auxOwner != AUX_MODE2_PHOTO || cached != slot) {
      withTarget(&aux, W, H, [&] { loadToActive(slot); });
      auxOwner = AUX_MODE2_PHOTO;
      cached = slot;
      directCached = -1;
    }
    blitAux();

    const float a = clamp01(1 - (since(shownAt, now) - 1500) / 400);
    if (a > 0)
      for (int i = 0; i < 5; i++) {
        const bool on = i == slot;
        rectA(CX - 14 + i * 7 - on, on ? 152 : 153, on ? 3 : 2, on ? 3 : 2, on ? C::WHITE : C::ZZZ, a);
      }
  } else {
    // Fallback hemat CPU/flash: decode JPG sekali saja saat slot berubah
    if (directCached != slot) {
      loadToActive(slot);
      directCached = slot;
    }
  }
}

}  // namespace mode2