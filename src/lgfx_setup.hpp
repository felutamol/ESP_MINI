#pragma once
#include <LovyanGFX.hpp>
#include "config.h"

class LGFX_MiniDesk : public lgfx::LGFX_Device {
#if USE_PANEL_ST7735S
  lgfx::Panel_ST7735S _panel_instance;
#else
  lgfx::Panel_ST7735  _panel_instance;
#endif
  lgfx::Bus_SPI _bus_instance;

public:
  LGFX_MiniDesk() {
    {
      auto cfg = _bus_instance.config();
      cfg.spi_host    = SPI2_HOST;
      cfg.spi_mode    = PANEL_SPI_MODE;
      cfg.freq_write  = SPI_FREQ_WRITE;
      cfg.freq_read   = 4000000;
      cfg.spi_3wire   = false;
      cfg.use_lock    = true;
      cfg.dma_channel = SPI_DMA_CH_AUTO;  // Terverifikasi OK di ESP32-C3
      cfg.pin_sclk    = PIN_TFT_SCK;
      cfg.pin_mosi    = PIN_TFT_SDA;
      cfg.pin_miso    = -1;
      cfg.pin_dc      = PIN_TFT_DC;
      _bus_instance.config(cfg);
      _panel_instance.setBus(&_bus_instance);
    }

    {
      auto cfg = _panel_instance.config();
      cfg.pin_cs           = PIN_TFT_CS;
      cfg.pin_rst          = PIN_TFT_RST;
      cfg.pin_busy         = -1;
      cfg.panel_width      = TFT_W;
      cfg.panel_height     = TFT_H;
      cfg.memory_width     = TFT_W;
      cfg.memory_height    = TFT_H;
      cfg.offset_x         = PANEL_OFFSET_X;
      cfg.offset_y         = PANEL_OFFSET_Y;
      cfg.offset_rotation  = 0;
      cfg.dummy_read_pixel = 8;
      cfg.dummy_read_bits  = 1;
      cfg.readable         = false;
      cfg.invert           = PANEL_INVERT;
      cfg.rgb_order        = PANEL_RGB_ORDER;
      cfg.dlen_16bit       = false;
      cfg.bus_shared       = false;
      _panel_instance.config(cfg);
    }

    setPanel(&_panel_instance);
  }
};

inline void tftHardReset() {
  pinMode(PIN_TFT_RST, OUTPUT);
  digitalWrite(PIN_TFT_RST, HIGH);
  delay(30);
  digitalWrite(PIN_TFT_RST, LOW);
  delay(80);
  digitalWrite(PIN_TFT_RST, HIGH);
  delay(150);
}
