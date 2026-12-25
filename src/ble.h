#pragma once
#include <Arduino.h>
#include <NimBLEDevice.h>
#include <LittleFS.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>
#include "config.h"
#include "gfx.h"

// Kompatibel NimBLE-Arduino@^1.4.2 (ESP32-C3 Mini)
// Mode manual penuh: buka/tutup HANYA dengan Long Press (tanpa timeout & tanpa auto-disconnect)
namespace ble {

static constexpr const char* SVC_UUID    = "7a100001-b5a3-f393-e0a9-e50e24dcca9e";
static constexpr const char* CMD_UUID    = "7a100002-b5a3-f393-e0a9-e50e24dcca9e";
static constexpr const char* PHOTO_UUID  = "7a100003-b5a3-f393-e0a9-e50e24dcca9e";
static constexpr const char* CARD_UUID   = "7a100004-b5a3-f393-e0a9-e50e24dcca9e";
static constexpr const char* STATUS_UUID = "7a100005-b5a3-f393-e0a9-e50e24dcca9e";

struct Callbacks {
  void (*onPhotoUpdated)(int slot) = nullptr;
  void (*onCardUpdated)(int slot, const std::string& title,
                        const std::string& body, const std::string& from) = nullptr;
  void (*onResetCards)() = nullptr;
  void (*onBeforeBleStart)() = nullptr;
  void (*onGetBattery)(int& batMv, int& batPct) = nullptr;
  void (*onBleStopped)() = nullptr;
};

static Callbacks cb;
static NimBLEServer*         pServer = nullptr;
static NimBLECharacteristic* pStatus = nullptr;

static bool              bleInited = false;
static volatile bool     active = false;
static volatile bool     connected = false;
static volatile bool     needAdvRestart = false;
static volatile uint32_t advRestartAt = 0;
static volatile bool     disconnectCleanupPending = false;
static volatile bool     strayDisconnectPending = false;
static volatile bool     evtConnected = false;
static volatile bool     evtDisconnected = false;

// State UI hemat SPI (hanya redraw bila berubah)
static volatile bool uiDirty = true;
static uint8_t       lastUiState = 255;
static int           lastUiPct = -1;
static uint32_t      doneFlashUntil = 0;

// Queue perintah CMD dari task NimBLE ke loop()
static portMUX_TYPE cmdMux = portMUX_INITIALIZER_UNLOCKED;
static char cmdQ[8][40];
static volatile uint8_t cmdHead = 0, cmdTail = 0;

// Staging buffer foto & kartu (diproteksi mutex)
static SemaphoreHandle_t bufMtx = nullptr;
static uint8_t* photoBuf = nullptr;
static volatile bool   photoAccepting = false;
static volatile int    photoSlot = -1;
static volatile size_t photoExpected = 0;
static volatile size_t photoReceived = 0;

static uint8_t* cardBuf = nullptr;
static volatile bool   cardAccepting = false;
static volatile size_t cardExpected = 0;
static volatile size_t cardReceived = 0;

inline bool isActive() { return active; }
inline bool isTransferring() { return photoAccepting || cardAccepting; }

static void ensureMutex() {
  if (!bufMtx) bufMtx = xSemaphoreCreateMutex();
}

static void disconnectAllPeers() {
  if (!pServer) return;
  std::vector<uint16_t> peers = pServer->getPeerDevices();
  for (uint16_t h : peers) {
    pServer->disconnect(h);
  }
}

static void pushCmd(const char* s, size_t len) {
  portENTER_CRITICAL(&cmdMux);
  uint8_t next = (cmdHead + 1) & 7;
  if (next != cmdTail) {
    size_t n = (len < sizeof(cmdQ[0]) - 1) ? len : (sizeof(cmdQ[0]) - 1);
    memcpy(cmdQ[cmdHead], s, n);
    cmdQ[cmdHead][n] = '\0';
    cmdHead = next;
  }
  portEXIT_CRITICAL(&cmdMux);
}

static bool popCmd(char* out, size_t outSz) {
  bool ok = false;
  portENTER_CRITICAL(&cmdMux);
  if (cmdTail != cmdHead) {
    strncpy(out, cmdQ[cmdTail], outSz - 1);
    out[outSz - 1] = '\0';
    cmdTail = (cmdTail + 1) & 7;
    ok = true;
  }
  portEXIT_CRITICAL(&cmdMux);
  return ok;
}

static void freeStaging() {
  ensureMutex();
  xSemaphoreTake(bufMtx, portMAX_DELAY);
  photoAccepting = false;
  if (photoBuf) { free(photoBuf); photoBuf = nullptr; }
  photoSlot = -1; photoExpected = 0; photoReceived = 0;

  cardAccepting = false;
  if (cardBuf) { free(cardBuf); cardBuf = nullptr; }
  cardExpected = 0; cardReceived = 0;
  xSemaphoreGive(bufMtx);
  uiDirty = true;
}

static void notifyAck(const char* ev) {
  if (!active || !pStatus || !connected) return;
  int mv = 0, pct = -1;
  if (cb.onGetBattery) cb.onGetBattery(mv, pct);
  char buf[128];
  snprintf(buf, sizeof(buf),
           "{\"ev\":\"%s\",\"mv\":%d,\"pct\":%d,\"h\":%lu}",
           ev, mv, pct, (unsigned long)ESP.getFreeHeap());
  pStatus->setValue(reinterpret_cast<uint8_t*>(buf), strlen(buf));
  pStatus->notify();
}

static bool readJsonStr(const char* src, size_t len, const char* key, std::string& out) {
  out.clear();
  char pat[16];
  snprintf(pat, sizeof(pat), "\"%s\"", key);
  const char* p = strstr(src, pat);
  if (!p || (size_t)(p - src) >= len) return false;
  p += strlen(pat);
  while ((size_t)(p - src) < len && (*p == ' ' || *p == '\t' || *p == ':')) p++;
  if ((size_t)(p - src) >= len || *p != '"') return false;
  p++;
  while ((size_t)(p - src) < len) {
    char c = *p++;
    if (c == '"') return true;
    if (c == '\\' && (size_t)(p - src) < len) {
      char e = *p++;
      if      (e == 'n')  out.push_back('\n');
      else if (e == 'r')  out.push_back('\r');
      else if (e == 't')  out.push_back('\t');
      else if (e == '\\') out.push_back('\\');
      else if (e == '"')  out.push_back('"');
      else if (e == '/')  out.push_back('/');
      else out.push_back(e);
    } else {
      out.push_back(c);
    }
  }
  return false;
}

static bool readJsonInt(const char* src, size_t len, const char* key, int& outVal) {
  char pat[16];
  snprintf(pat, sizeof(pat), "\"%s\"", key);
  const char* p = strstr(src, pat);
  if (!p || (size_t)(p - src) >= len) return false;
  p += strlen(pat);
  while ((size_t)(p - src) < len && (*p == ' ' || *p == '\t' || *p == ':')) p++;
  if ((size_t)(p - src) >= len) return false;
  outVal = atoi(p);
  return true;
}

static bool parseCardJson(const char* src, size_t len, int& slot,
                          std::string& t, std::string& b, std::string& f) {
  if (!readJsonInt(src, len, "s", slot)) return false;
  if (slot < 0 || slot >= 3) return false;
  readJsonStr(src, len, "t", t);
  readJsonStr(src, len, "b", b);
  readJsonStr(src, len, "f", f);
  return true;
}

inline void loadSavedCards() {
  if (!cb.onCardUpdated) return;
  for (int i = 0; i < 3; i++) {
    char path[16];
    snprintf(path, sizeof(path), "/c%d.json", i);
    if (!LittleFS.exists(path)) continue;
    File fp = LittleFS.open(path, "r");
    if (!fp) continue;
    size_t sz = fp.size();
    if (sz == 0 || sz > MAX_CARD_JSON) { fp.close(); continue; }
    std::string raw(sz, '\0');
    fp.read(reinterpret_cast<uint8_t*>(&raw[0]), sz);
    fp.close();
    int slot = i;
    std::string t, b, f;
    if (parseCardJson(raw.c_str(), raw.size(), slot, t, b, f)) {
      cb.onCardUpdated(slot, t, b, f);
    }
  }
}

// --- NimBLE Callbacks ---
class ServerCb : public NimBLEServerCallbacks {
  void onConnect(NimBLEServer*) override {
    if (!active) {
      strayDisconnectPending = true;
      return;
    }
    connected = true;
    needAdvRestart = false;
    evtConnected = true;
    uiDirty = true;
  }
  void onDisconnect(NimBLEServer*) override {
    connected = false;
    if (!active) return;
    disconnectCleanupPending = true;
    evtDisconnected = true;
    // Tetap hidup: siapkan advertising ulang agar bisa langsung reconnect tanpa reset
    advRestartAt = millis() + 150;
    needAdvRestart = true;
    uiDirty = true;
  }
};

class CmdCb : public NimBLECharacteristicCallbacks {
  void onWrite(NimBLECharacteristic* c) override {
    if (!active) return;
    auto v = c->getValue();
    if (v.size() > 0) pushCmd(reinterpret_cast<const char*>(v.data()), v.size());
  }
};

class PhotoCb : public NimBLECharacteristicCallbacks {
  void onWrite(NimBLECharacteristic* c) override {
    if (!active || !bufMtx) return;
    auto v = c->getValue();
    if (v.size() == 0) return;
    if (xSemaphoreTake(bufMtx, pdMS_TO_TICKS(50)) == pdTRUE) {
      if (photoAccepting && photoBuf && photoReceived < photoExpected) {
        size_t take = v.size();
        if (photoReceived + take > photoExpected) take = photoExpected - photoReceived;
        memcpy(photoBuf + photoReceived, v.data(), take);
        photoReceived += take;
      }
      xSemaphoreGive(bufMtx);
    }
  }
};

class CardCb : public NimBLECharacteristicCallbacks {
  void onWrite(NimBLECharacteristic* c) override {
    if (!active || !bufMtx) return;
    auto v = c->getValue();
    if (v.size() == 0) return;
    if (xSemaphoreTake(bufMtx, pdMS_TO_TICKS(50)) == pdTRUE) {
      if (cardAccepting && cardBuf && cardReceived < cardExpected) {
        size_t take = v.size();
        if (cardReceived + take > cardExpected) take = cardExpected - cardReceived;
        memcpy(cardBuf + cardReceived, v.data(), take);
        cardReceived += take;
      }
      xSemaphoreGive(bufMtx);
    }
  }
};

static ServerCb serverCb;
static CmdCb    cmdCb;
static PhotoCb  photoCb;
static CardCb   cardCb;

static void ensureBleInit() {
  if (bleInited) return;

  NimBLEDevice::init(BLE_DEVICE_NAME);
  NimBLEDevice::setMTU(247);
  NimBLEDevice::setPower(ESP_PWR_LVL_N0);

  pServer = NimBLEDevice::createServer();
  pServer->setCallbacks(&serverCb);
  pServer->advertiseOnDisconnect(false);

  NimBLEService* svc = pServer->createService(SVC_UUID);
  NimBLECharacteristic* pCmd = svc->createCharacteristic(
      CMD_UUID, NIMBLE_PROPERTY::WRITE | NIMBLE_PROPERTY::WRITE_NR);
  pCmd->setCallbacks(&cmdCb);

  NimBLECharacteristic* pPhoto = svc->createCharacteristic(
      PHOTO_UUID, NIMBLE_PROPERTY::WRITE | NIMBLE_PROPERTY::WRITE_NR);
  pPhoto->setCallbacks(&photoCb);

  NimBLECharacteristic* pCard = svc->createCharacteristic(
      CARD_UUID, NIMBLE_PROPERTY::WRITE | NIMBLE_PROPERTY::WRITE_NR);
  pCard->setCallbacks(&cardCb);

  pStatus = svc->createCharacteristic(
      STATUS_UUID, NIMBLE_PROPERTY::READ | NIMBLE_PROPERTY::NOTIFY);

  svc->start();

  NimBLEAdvertising* adv = NimBLEDevice::getAdvertising();
  adv->addServiceUUID(SVC_UUID);
  adv->setScanResponse(true);
  adv->setMinPreferred(0x06);

  bleInited = true;
  Serial.printf("[BLE] Stack init sekali | heap=%lu maxAlloc=%lu\n",
                (unsigned long)ESP.getFreeHeap(),
                (unsigned long)ESP.getMaxAllocHeap());
}

static void handleCmd(const char* cmd) {
  if (strncmp(cmd, "BEGIN:", 6) == 0) {
    int slot = -1;
    unsigned long sz = 0;
    if (sscanf(cmd + 6, "%d:%lu", &slot, &sz) != 2 || slot < 0 || slot >= 5 || sz < 4 || sz > MAX_JPG_BYTES) {
      notifyAck("err_size");
      return;
    }
    freeStaging();
    uint8_t* tmp = static_cast<uint8_t*>(malloc(sz));
    if (!tmp) {
      notifyAck("err_oom");
      return;
    }
    xSemaphoreTake(bufMtx, portMAX_DELAY);
    photoBuf = tmp;
    photoSlot = slot;
    photoExpected = sz;
    photoReceived = 0;
    photoAccepting = true;
    xSemaphoreGive(bufMtx);
    uiDirty = true;
    notifyAck("ready");
  }
  else if (strcmp(cmd, "END") == 0) {
    xSemaphoreTake(bufMtx, portMAX_DELAY);
    photoAccepting = false;
    uint8_t* data = photoBuf;
    size_t rx = photoReceived, ex = photoExpected;
    int slot = photoSlot;
    xSemaphoreGive(bufMtx);

    if (!data || slot < 0 || rx != ex || rx < 4) {
      freeStaging();
      notifyAck("err_incomplete");
      return;
    }
    if (data[0] != 0xFF || data[1] != 0xD8 || data[rx - 2] != 0xFF || data[rx - 1] != 0xD9) {
      freeStaging();
      notifyAck("err_jpg");
      return;
    }

    File fp = LittleFS.open("/tmp.jpg", "w");
    size_t wr = fp ? fp.write(data, rx) : 0;
    if (fp) fp.close();
    freeStaging();

    if (wr != rx) {
      LittleFS.remove("/tmp.jpg");
      notifyAck("err_fs");
      return;
    }
    char target[16];
    snprintf(target, sizeof(target), "/p%d.jpg", slot);
    LittleFS.remove(target);
    if (!LittleFS.rename("/tmp.jpg", target)) {
      LittleFS.remove("/tmp.jpg");
      notifyAck("err_fs");
      return;
    }
    if (cb.onPhotoUpdated) cb.onPhotoUpdated(slot);
    char ev[20];
    snprintf(ev, sizeof(ev), "saved:%d", slot);
    notifyAck(ev);
  }
  else if (strncmp(cmd, "CBEGIN:", 7) == 0) {
    unsigned long sz = strtoul(cmd + 7, nullptr, 10);
    if (sz < 2 || sz > MAX_CARD_JSON) {
      notifyAck("err_size");
      return;
    }
    freeStaging();
    uint8_t* tmp = static_cast<uint8_t*>(malloc(sz + 1));
    if (!tmp) {
      notifyAck("err_oom");
      return;
    }
    xSemaphoreTake(bufMtx, portMAX_DELAY);
    cardBuf = tmp;
    cardExpected = sz;
    cardReceived = 0;
    cardAccepting = true;
    xSemaphoreGive(bufMtx);
    uiDirty = true;
    notifyAck("cready");
  }
  else if (strcmp(cmd, "CEND") == 0) {
    xSemaphoreTake(bufMtx, portMAX_DELAY);
    cardAccepting = false;
    uint8_t* data = cardBuf;
    size_t rx = cardReceived, ex = cardExpected;
    xSemaphoreGive(bufMtx);

    if (!data || rx != ex || rx < 2) {
      freeStaging();
      notifyAck("err_incomplete");
      return;
    }
    data[rx] = '\0';
    int slot = -1;
    std::string t, b, f;
    if (!parseCardJson(reinterpret_cast<const char*>(data), rx, slot, t, b, f)) {
      freeStaging();
      notifyAck("err_json");
      return;
    }

    File fp = LittleFS.open("/ctmp.json", "w");
    size_t wr = fp ? fp.write(data, rx) : 0;
    if (fp) fp.close();
    freeStaging();

    if (wr != rx) {
      LittleFS.remove("/ctmp.json");
      notifyAck("err_fs");
      return;
    }
    char target[16];
    snprintf(target, sizeof(target), "/c%d.json", slot);
    LittleFS.remove(target);
    if (!LittleFS.rename("/ctmp.json", target)) {
      LittleFS.remove("/ctmp.json");
      notifyAck("err_fs");
      return;
    }
    if (cb.onCardUpdated) cb.onCardUpdated(slot, t, b, f);
    char ev[20];
    snprintf(ev, sizeof(ev), "card_ok:%d", slot);
    notifyAck(ev);
  }
  else if (strncmp(cmd, "DEL_PHOTO:", 10) == 0) {
    int slot = atoi(cmd + 10);
    if (slot < 0 || slot >= 5) { notifyAck("err_slot"); return; }
    char target[16];
    snprintf(target, sizeof(target), "/p%d.jpg", slot);
    LittleFS.remove(target);
    if (cb.onPhotoUpdated) cb.onPhotoUpdated(slot);
    char ev[16];
    snprintf(ev, sizeof(ev), "del:%d", slot);
    notifyAck(ev);
  }
  else if (strcmp(cmd, "RST_CARDS") == 0) {
    for (int i = 0; i < 3; i++) {
      char target[16];
      snprintf(target, sizeof(target), "/c%d.json", i);
      LittleFS.remove(target);
    }
    if (cb.onResetCards) cb.onResetCards();
    notifyAck("cards_rst");
  }
  else if (strcmp(cmd, "ABORT") == 0) {
    freeStaging();
    notifyAck("aborted");
  }
  else if (strcmp(cmd, "DONE") == 0) {
    // Manual mode: kirim ack "done" saja, BLE TETAP AKTIF sampai Long Press
    notifyAck("done");
    doneFlashUntil = millis() + 1500;
    uiDirty = true;
    Serial.println("[BLE] DONE diterima (BLE tetap aktif, tahan tombol utk tutup)");
  }
}

inline void init(const Callbacks& callbacks) {
  cb = callbacks;
  ensureMutex();
}

inline void stop() {
  if (!active) return;
  active = false;
  freeStaging();
  connected = false;
  needAdvRestart = false;
  disconnectCleanupPending = false;
  evtConnected = false;
  evtDisconnected = false;
  doneFlashUntil = 0;

  if (bleInited) {
    NimBLEDevice::getAdvertising()->stop();
    disconnectAllPeers();
  }
  if (cb.onBleStopped) cb.onBleStopped();
  Serial.printf("[BLE] OFF | heap=%lu maxAlloc=%lu\n",
                (unsigned long)ESP.getFreeHeap(),
                (unsigned long)ESP.getMaxAllocHeap());
}

inline void start() {
  if (active) return;
  if (cb.onBeforeBleStart) cb.onBeforeBleStart();
  ensureMutex();
  portENTER_CRITICAL(&cmdMux);
  cmdHead = cmdTail = 0;
  portEXIT_CRITICAL(&cmdMux);

  connected = false;
  needAdvRestart = false;
  disconnectCleanupPending = false;
  strayDisconnectPending = false;
  evtConnected = false;
  evtDisconnected = false;
  doneFlashUntil = 0;
  lastUiState = 255;
  lastUiPct = -1;
  uiDirty = true;

  ensureBleInit();
  active = true;

  if (pServer->getConnectedCount() > 0) {
    disconnectAllPeers();
    advRestartAt = millis() + 150;
    needAdvRestart = true;
  } else {
    NimBLEDevice::getAdvertising()->start();
  }
  Serial.printf("[BLE] ON (manual close) | heap=%lu maxAlloc=%lu\n",
                (unsigned long)ESP.getFreeHeap(),
                (unsigned long)ESP.getMaxAllocHeap());
}

inline void update() {
  if (strayDisconnectPending) {
    strayDisconnectPending = false;
    disconnectAllPeers();
  }
  if (!active) return;

  if (evtConnected) {
    evtConnected = false;
    Serial.println("[BLE] HP terhubung");
  }
  if (evtDisconnected) {
    evtDisconnected = false;
    Serial.println("[BLE] HP terputus — siap reconnect");
  }
  if (disconnectCleanupPending) {
    disconnectCleanupPending = false;
    freeStaging();
  }

  char cmd[40];
  while (popCmd(cmd, sizeof(cmd))) {
    handleCmd(cmd);
  }

  if (needAdvRestart && !connected && pServer && pServer->getConnectedCount() == 0) {
    if ((int32_t)(millis() - advRestartAt) >= 0) {
      needAdvRestart = false;
      NimBLEDevice::getAdvertising()->start();
      Serial.println("[BLE] Advertising restart");
    }
  }
}

// Mengembalikan true hanya jika canvas perlu di-push ke TFT (nol beban SPI saat diam)
inline bool drawStatusScreen() {
  uint8_t st = 0;  // 0=WAIT, 1=CONNECTED, 2=RX JPG, 3=RX CARD, 4=DONE FLASH
  int pct = -1;
  const uint32_t cur = millis();

  if (doneFlashUntil != 0) {
    if ((int32_t)(cur - doneFlashUntil) < 0) {
      st = 4;
    } else {
      doneFlashUntil = 0;
      uiDirty = true;
    }
  }

  if (st != 4) {
    if (photoAccepting && photoExpected > 0) {
      const size_t rx = photoReceived, ex = photoExpected;
      const int raw = (ex > 0) ? (int)(rx * 100 / ex) : 0;
      st = 2;
      pct = (raw >= 100) ? 100 : (raw / 5) * 5;
    } else if (cardAccepting && cardExpected > 0) {
      const size_t rx = cardReceived, ex = cardExpected;
      const int raw = (ex > 0) ? (int)(rx * 100 / ex) : 0;
      st = 3;
      pct = (raw >= 100) ? 100 : (raw / 5) * 5;
    } else if (connected) {
      st = 1;
    } else {
      st = 0;
    }
  }

  if (!uiDirty && st == lastUiState && pct == lastUiPct) return false;
  uiDirty = false;
  lastUiState = st;
  lastUiPct = pct;

  canvas.fillScreen(C::BG);
  canvas.drawRoundRect(8, 8, W - 16, H - 16, 8, C::SAGE);

  canvas.setTextDatum(textdatum_t::middle_center);
  canvas.setFont(&fonts::DejaVu12);
  canvas.setTextColor(C::CREAM, C::BG);
  canvas.drawString("BLE MODE", CX, 32);

  const char* sub = "MENUNGGU HP";
  char big[16];
  bool showBar = false;

  if (st == 4) {
    sub = "TERSIMPAN!";
    strcpy(big, "OK");
  } else if (st == 2) {
    showBar = true;
    sub = "TERIMA JPG";
    snprintf(big, sizeof(big), "%d%%", pct);
  } else if (st == 3) {
    showBar = true;
    sub = "TERIMA KARTU";
    snprintf(big, sizeof(big), "%d%%", pct);
  } else if (st == 1) {
    sub = "TERHUBUNG";
    strcpy(big, "SIAP");
  } else {
    sub = "MENUNGGU HP";
    strcpy(big, "AKTIF");
  }

  canvas.setFont(&fonts::DejaVu9);
  canvas.setTextColor(C::SAGE, C::BG);
  canvas.drawString(sub, CX, 56);

  canvas.setFont(&fonts::DejaVu18);
  canvas.setTextColor(C::CREAM, C::BG);
  canvas.drawString(big, CX, 78);

  if (showBar) {
    canvas.drawRoundRect(16, 102, 96, 10, 3, C::Q_FRAME);
    int pw = (92 * pct) / 100;
    if (pw > 0) canvas.fillRect(18, 104, pw, 6, C::SAGE);
  } else if (st != 4) {
    canvas.setFont(&fonts::Font0);
    canvas.setTextColor(C::ZZZ, C::BG);
    canvas.drawString(st == 1 ? "Pilih foto/kartu" : "Buka dashboard", CX, 106);
    canvas.drawString(st == 1 ? "di Chrome HP"     : "lalu Connect",    CX, 118);
  }

  canvas.setFont(&fonts::Font0);
  canvas.setTextColor(C::ZZZ, C::BG);
  canvas.drawString("Tahan = Tutup BLE", CX, 138);
  canvas.setTextDatum(textdatum_t::top_left);
  return true;
}

} // namespace ble