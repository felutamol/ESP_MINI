#pragma once
#include <Arduino.h>

// ===================== PINOUT ESP32-C3 SUPERMINI =====================
constexpr int8_t PIN_TFT_SCK  = 4;
constexpr int8_t PIN_TFT_SDA  = 6;   // MOSI
constexpr int8_t PIN_TFT_RST  = 10;
constexpr int8_t PIN_TFT_DC   = 7;
constexpr int8_t PIN_TFT_CS   = 5;   // Terkonfirmasi CS active-LOW (bukan BLK)
constexpr int8_t PIN_BTN_INT  = 1;   // Tombol Interrupt (INPUT_PULLUP -> GND)

// Pin cadangan untuk PCB final (biarkan kosong saat tes breadboard)
constexpr int8_t PIN_TFT_PWR  = 3;   // AO3401 active-LOW (digital ON/OFF, bukan PWM)
constexpr int8_t PIN_BAT_ADC  = 0;   // ADC1_CH0 untuk tegangan baterai

// ===================== OPSI HARDWARE =====================
#define USE_TFT_POWER_MOSFET  0
#define USE_BACKLIGHT_PIN     0
#define USE_BAT_ADC           0      // 0 = tes USB/breadboard, 1 = PCB final (divider di GPIO0)
#define USE_LOW_CPU_CLOCK     1
#define CPU_MHZ               80

// ===================== KALIBRASI PANEL ST7735 (TERVERIFIKASI) =====================
#define USE_PANEL_ST7735S     1

constexpr uint16_t TFT_W            = 128;
constexpr uint16_t TFT_H            = 160;
constexpr int16_t  PANEL_OFFSET_X   = 0;
constexpr int16_t  PANEL_OFFSET_Y   = 0;
constexpr bool     PANEL_RGB_ORDER  = true;      // BGR (merah/biru tertukar jika false)
constexpr bool     PANEL_INVERT     = false;
constexpr uint8_t  PANEL_ROTATION   = 2;         // Orientasi portrait 180° (OK)

constexpr uint8_t  PANEL_SPI_MODE   = 0;
constexpr uint32_t SPI_FREQ_WRITE   = 20000000;  // 20 MHz stabil
// DMA menggunakan SPI_DMA_CH_AUTO di src/lgfx_setup.hpp

// ===================== TIMING & FPS =====================
constexpr uint32_t TARGET_FRAME_MS  = 33;    // ~30 FPS
constexpr uint32_t EDGE_DEBOUNCE_MS = 30;
constexpr uint32_t CLICK_WIN_MS     = 350;
constexpr uint32_t LONG_PRESS_MS    = 1500;

// ===================== FITUR =====================
#define AUTO_SLEEP      0      // 1 = tidur otomatis setelah idle (default simulator: mati)
#define FUR_TUFT        1      // bulu telinga
#define AUTO_BLINK      1
constexpr uint32_t SLEEP_IDLE_MS  = 10000;
constexpr uint32_t BOOT_MS        = 2400;   // lama sapaan "Ohayou!"

// ===================== BLE UPLOAD (BURST MODE) =====================
constexpr uint32_t    BLE_TIMEOUT_MS  = 60000;         // pengaman auto-off 60 dtk jika batal upload
constexpr const char* BLE_DEVICE_NAME = "MiniDesk-C3"; // wajib diawali "MiniDesk" (cocok filter web)
constexpr size_t      MAX_JPG_BYTES   = 24576;         // maks 24 KB per foto
constexpr size_t      MAX_CARD_JSON   = 1536;          // maks 1.5 KB per kartu