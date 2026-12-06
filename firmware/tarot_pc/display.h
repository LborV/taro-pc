#pragma once
// CrowPanel 5.0" (DIS07050H) RGB panel for LovyanGFX — pins from the Elecrow wiki.
#define LGFX_USE_V1
#include <LovyanGFX.hpp>
#include <lgfx/v1/platforms/esp32s3/Panel_RGB.hpp>
#include <lgfx/v1/platforms/esp32s3/Bus_RGB.hpp>

class LGFX : public lgfx::LGFX_Device {
public:
  lgfx::Bus_RGB _bus; lgfx::Panel_RGB _panel; lgfx::Light_PWM _light;
  LGFX() {
    { auto c = _panel.config(); c.memory_width = c.panel_width = 800; c.memory_height = c.panel_height = 480;
      c.offset_x = c.offset_y = 0; _panel.config(c); }
    { auto c = _panel.config_detail(); c.use_psram = 1; _panel.config_detail(c); }
    { auto c = _bus.config(); c.panel = &_panel;
      c.pin_d0 = GPIO_NUM_8;  c.pin_d1 = GPIO_NUM_3;  c.pin_d2 = GPIO_NUM_46; c.pin_d3 = GPIO_NUM_9;  c.pin_d4 = GPIO_NUM_1;
      c.pin_d5 = GPIO_NUM_5;  c.pin_d6 = GPIO_NUM_6;  c.pin_d7 = GPIO_NUM_7;  c.pin_d8 = GPIO_NUM_15; c.pin_d9 = GPIO_NUM_16; c.pin_d10 = GPIO_NUM_4;
      c.pin_d11 = GPIO_NUM_45; c.pin_d12 = GPIO_NUM_48; c.pin_d13 = GPIO_NUM_47; c.pin_d14 = GPIO_NUM_21; c.pin_d15 = GPIO_NUM_14;
      c.pin_henable = GPIO_NUM_40; c.pin_vsync = GPIO_NUM_41; c.pin_hsync = GPIO_NUM_39; c.pin_pclk = GPIO_NUM_0;
      c.freq_write = 15000000;
      c.hsync_polarity = 0; c.hsync_front_porch = 8; c.hsync_pulse_width = 4; c.hsync_back_porch = 43;
      c.vsync_polarity = 0; c.vsync_front_porch = 8; c.vsync_pulse_width = 4; c.vsync_back_porch = 12;
      c.pclk_active_neg = 1; c.de_idle_high = 0; c.pclk_idle_high = 0;
      _bus.config(c); }
    _panel.setBus(&_bus);
    { auto c = _light.config(); c.pin_bl = GPIO_NUM_2; _light.config(c); _panel.light(&_light); }
    setPanel(&_panel);
  }
};
