// Mini ESP32-C3: Mode 1 Chibi, Mode 2 Foto, Mode 3 Kartu
#include <Arduino.h>
#include <LittleFS.h>
#include "config.h"
#include "lgfx_setup.hpp"
#include "input.h"
#include "gfx.h"
#include "mode1.h"
#include "mode2.h"
#include "mode3.h"
#include "ble.h"

SET_LOOP_TASK_STACK_SIZE(16 * 1024);

static LGFX_MiniDesk tft;
static ButtonInput button;
static int mode = 1;
static bool wasBleActive = false;
static bool forceRedraw = true;
static bool bleToggledOnce = false;
static uint32_t lastBleToggleMs = 0;
static uint32_t modeAt = 0xFFF00000u, bootAt = 0, lastFrame = 0;
static uint32_t statAt = 0, frameCount = 0, drawUs = 0, pushUs = 0;

// ===================== CALLBACK BLE =====================
static void onPhotoUpdated(int slot) {
  mode2::leave();
  mode2::setSlot(slot, millis());
  forceRedraw = true;
  Serial.printf("[BLE] Foto slot %d diperbarui\n", slot);
}

static void onCardUpdated(int slot, const std::string& title,
                          const std::string& body, const std::string& from) {
  mode3::setCard(slot, title, body, from);
  forceRedraw = true;
  Serial.printf("[BLE] Kartu slot %d diperbarui (judul=\"%s\", dari=\"%s\")\n",
                slot, title.c_str(), from.c_str());
}

static void onResetCards() {
  mode3::resetCards();
  forceRedraw = true;
  Serial.println("[BLE] Kartu dikembalikan ke default");
}

static void onBeforeBleStart() {
  if (mode == 2) mode2::leave();
  if (mode == 3) mode3::releasePeek();
  aux.deleteSprite();  // bebaskan ~40 KB RAM untuk NimBLE + buffer foto
}

static void onBleStopped() {
  const size_t need = (size_t)W * H * 2 + 8192;
  if (ESP.getMaxAllocHeap() >= need) {
    aux.setColorDepth(16);
    if (aux.createSprite(W, H) == nullptr) {
      Serial.println("[WARN] aux gagal dibuat ulang pasca-BLE");
    }
  } else {
    Serial.printf("[WARN] RAM ketat (maxAlloc=%lu), aux tetap nonaktif\n",
                  (unsigned long)ESP.getMaxAllocHeap());
  }
  mode1::cachedF0 = -1;
  mode1::cachedF1 = -1;
  mode3::invalidateCardCache();
  if (mode == 2) mode2::enter(millis());
  if (mode == 1) mode1::lastT = 0;
  forceRedraw = true;
}

static void onGetBattery(int& batMv, int& batPct) {
#if defined(USE_BAT_ADC) && USE_BAT_ADC
  uint32_t sum = 0;
  for (int i = 0; i < 8; i++) sum += analogReadMilliVolts(PIN_BAT_ADC);
  const int mv = (int)((sum / 8) * 2);  // divider resistor 1:1 (x2) di GPIO0
  batMv = mv;
  if (mv < 2500) {
    batPct = -1;  // dianggap Daya USB / tanpa baterai
  } else {
    int pct = (mv - 3300) * 100 / (4200 - 3300);
    if (pct < 0) pct = 0;
    else if (pct > 100) pct = 100;
    batPct = pct;
  }
#else
  batMv = 0;
  batPct = -1;  // web otomatis menampilkan "Daya USB"
#endif
}

// ===================== MODE & INPUT =====================
static void switchMode(int m, uint32_t now) {
  if (mode == 2) mode2::leave();
  if (mode == 3) mode3::releasePeek();
  mode = m;
  modeAt = now;
  if (m == 1) mode1::lastT = 0;
  if (m == 2) mode2::enter(now);
  if (m == 3) mode3::closeAll();
  forceRedraw = true;
}

static void handle(ButtonEvent e, uint32_t now) {
  if (e == BTN_NONE) return;
  static const char *NAMES[] = {"", "Single", "Double", "Triple", "Long"};
  mode1::lastActivity = now;

  if (e == BTN_LONG_PRESS) {
    const uint32_t cur = millis();
    // Pengaman anti double-trigger bila tombol sedikit memantul saat ditekan lama
    if (bleToggledOnce && (uint32_t)(cur - lastBleToggleMs) < 400) return;
    bleToggledOnce = true;
    lastBleToggleMs = cur;

    if (ble::isActive()) ble::stop();
    else ble::start();
    forceRedraw = true;
    lastFrame = 0;
  } else if (!ble::isActive()) {
    if (e == BTN_TRIPLE_CLICK)      switchMode(mode % 3 + 1, now);
    else if (e == BTN_DOUBLE_CLICK) { if (mode == 3) mode3::nextCard(); }
    else if (mode == 1)             mode1::click(now);
    else if (mode == 2)             mode2::setSlot((mode2::slot + 1) % 5, now);
    else                            mode3::click(now);
    forceRedraw = true;
  }

  Serial.printf("[BTN] %s | mode=%d ekspresi=%d foto=%d kartu=%d BLE=%d\n",
                NAMES[e], mode, mode1::target, mode2::slot, mode3::slot,
                ble::isActive() ? 1 : 0);
}

static bool isStaticFrame(uint32_t now) {
  if (forceRedraw) return false;
  if (now - modeAt < 950) return false;  // biarkan badge "MODE X" selesai memudar

  if (mode == 2) {
    if (aux.getBuffer() != nullptr && now - mode2::shownAt < 2000) return false;
    return true;  // foto diam → hemat CPU & SPI
  }
  if (mode == 3) {
    const auto& ck = mode3::cards[mode3::slot];
    const auto& cs = mode3::st[mode3::slot];
    if (cs.phase == mode3::OPEN && (ck.type == mode3::LETTER || cs.act < 0)) return true;
    if (cs.phase == mode3::CLOSED && ck.type != mode3::QUOTE) return true;
  }
  return false;
}

static void overlays(uint32_t now) {
  resetXform();
  if (mode == 1 && now - bootAt < BOOT_MS) {
    for (int dx = -1; dx <= 1; dx++)
      for (int dy = -1; dy <= 1; dy++)
        if (dx || dy) stext("Ohayou!", CX + dx, 150 + dy, &fonts::DejaVu9, C::LINE);
    stext("Ohayou!", CX, 150, &fonts::DejaVu9, C::WHITE);
  }
  if (mode == 2 && aux.getBuffer() == nullptr) return;
  const uint32_t mt = now - modeAt;
  if (mt < 900) {
    const float a = clamp01(1 - ((float)mt - 500) / 400);
    rectA(3, 3, 40, 12, C::BG, .9f * a);
    char buf[16];
    snprintf(buf, sizeof(buf), "MODE %d", mode);
    stext(buf, 23, 9, &fonts::Font0, blend565(C::WHITE, C::BG, (int)(a * 32)));
  }
}

void setup() {
  Serial.begin(115200);
  Serial.setTxTimeoutMs(0);
#if USE_LOW_CPU_CLOCK
  setCpuFrequencyMhz(CPU_MHZ);
#endif
#if USE_TFT_POWER_MOSFET
  pinMode(PIN_TFT_PWR, OUTPUT);
  digitalWrite(PIN_TFT_PWR, LOW);
  delay(20);
#endif
#if defined(USE_BAT_ADC) && USE_BAT_ADC
  pinMode(PIN_BAT_ADC, INPUT);
#endif
  tftHardReset();
  tft.init();
  tft.setRotation(PANEL_ROTATION);
  tft.fillScreen((uint16_t)0);

  canvas.setColorDepth(16);
  if (canvas.createSprite(W, H) == nullptr) {
    while (true) { Serial.println("[ERR] canvas gagal dibuat"); delay(1000); }
  }
  aux.setColorDepth(16);
  if (aux.createSprite(W, H) == nullptr) {
    Serial.println("[WARN] aux cache tidak aktif, pakai render langsung");
  }

  if (!LittleFS.begin(true)) Serial.println("[ERR] LittleFS gagal mount");

  ble::Callbacks bleCb;
  bleCb.onPhotoUpdated   = onPhotoUpdated;
  bleCb.onCardUpdated    = onCardUpdated;
  bleCb.onResetCards     = onResetCards;
  bleCb.onBeforeBleStart = onBeforeBleStart;
  bleCb.onGetBattery     = onGetBattery;
  bleCb.onBleStopped     = onBleStopped;
  ble::init(bleCb);
  ble::loadSavedCards();

  randomSeed(esp_random());
  button.begin();
  bootAt = millis();
  mode1::lastActivity = bootAt;
}

void loop() {
  const uint32_t now = millis();
  handle(button.poll(now), now);
  ble::update();

  const bool bleNow = ble::isActive();
  if (bleNow != wasBleActive) {
    wasBleActive = bleNow;
    forceRedraw = true;
    lastFrame = 0;
  }

  if (bleNow) {
    if (ble::drawStatusScreen()) {
      tft.waitDMA();
      canvas.pushSprite(&tft, 0, 0);
    }
    delay(ble::isTransferring() ? 2 : 10);
    return;
  }

  if (!isStaticFrame(now)) {
    if (forceRedraw || now - lastFrame >= TARGET_FRAME_MS) {
      forceRedraw = false;
      lastFrame = now;
      tft.waitDMA();

      const uint32_t t0 = micros();
      resetXform();
      if (mode == 1)      mode1::frame(now);
      else if (mode == 2) mode2::frame(now);
      else                mode3::frame(now);
      overlays(now);
      const uint32_t t1 = micros();
      drawUs += (t1 - t0);

      canvas.pushSprite(&tft, 0, 0);
      pushUs += (micros() - t1);
      frameCount++;
    }
    delay(1);
  } else {
    delay(8);  // mode diam (foto / kartu statis) → CPU santai
  }

  if (now - statAt >= 3000) {
    if (frameCount)
      Serial.printf("FPS=%.1f draw=%.1fms push=%.1fms heap=%lu\n",
                    frameCount * 1000.0f / (now - statAt),
                    (drawUs / frameCount) / 1000.0f,
                    (pushUs / frameCount) / 1000.0f,
                    (unsigned long)ESP.getFreeHeap());
    statAt = now; frameCount = 0; drawUs = 0; pushUs = 0;
  }
}