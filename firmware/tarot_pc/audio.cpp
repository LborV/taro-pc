// WAV (16-bit PCM mono) from microSD through the on-board NS4168 I2S amplifier, in its own task.
#include "app.h"
#include <ESP_I2S.h>

static I2SClass i2s;
static bool ok = false;
static volatile bool stopReq = false, loopReq = false;
static String nextPath;
static volatile bool pending = false;
static TaskHandle_t task = nullptr;
static uint32_t curRate = 0;
static const float GAIN = 0.6f;

static bool openWav(File& f, uint32_t& rate, uint32_t& dataLen) {
  uint8_t h[12];
  if (f.read(h, 12) != 12 || memcmp(h, "RIFF", 4) || memcmp(h + 8, "WAVE", 4)) return false;
  rate = 22050; dataLen = 0;
  while (f.available() >= 8) {
    uint8_t ch[8]; f.read(ch, 8);
    uint32_t len = ch[4] | (ch[5] << 8) | (ch[6] << 16) | ((uint32_t)ch[7] << 24);
    if (!memcmp(ch, "fmt ", 4)) {
      uint8_t fmt[16]; f.read(fmt, 16);
      rate = fmt[4] | (fmt[5] << 8) | (fmt[6] << 16) | ((uint32_t)fmt[7] << 24);
      if (len > 16) f.seek(f.position() + len - 16);
    } else if (!memcmp(ch, "data", 4)) { dataLen = len; return true; }
    else f.seek(f.position() + len);
  }
  return false;
}

static void audioTask(void*) {
  static int16_t buf[512];
  for (;;) {
    if (!pending) { vTaskDelay(10); continue; }
    String path = nextPath; bool loop = loopReq; pending = false; stopReq = false;
    do {
      File f = SD.open(path);
      uint32_t rate, len;
      if (!f || !openWav(f, rate, len)) { if (f) f.close(); logln("audio: bad " + path); break; }
      if (rate != curRate) {
        i2s.end();
        i2s.setPins(PIN_I2S_BCLK, PIN_I2S_LRCK, PIN_I2S_DOUT);
        i2s.begin(I2S_MODE_STD, rate, I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_MONO);
        curRate = rate;
      }
      while (len && !stopReq && !pending) {
        size_t n = f.read((uint8_t*)buf, min((uint32_t)sizeof buf, len));
        if (!n) break;
        for (size_t i = 0; i < n / 2; i++) buf[i] = (int16_t)(buf[i] * GAIN);
        i2s.write((uint8_t*)buf, n);
        len -= n;
      }
      f.close();
    } while (loop && !stopReq && !pending);
    // flush the DMA with silence so the amp does not buzz on the last sample
    memset(buf, 0, sizeof buf);
    for (int i = 0; i < 4; i++) i2s.write((uint8_t*)buf, sizeof buf);
  }
}

void audioBegin() {
  i2s.setPins(PIN_I2S_BCLK, PIN_I2S_LRCK, PIN_I2S_DOUT);
  ok = i2s.begin(I2S_MODE_STD, 22050, I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_MONO);
  curRate = 22050;
  logln(String("audio: ") + (ok ? "ok" : "i2s failed"));
  xTaskCreatePinnedToCore(audioTask, "audio", 4096, nullptr, 3, &task, 0);
}

void audioPlay(const char* path, bool loop) {
  if (!task || !ok || !SD.exists(path)) return;
  nextPath = path; loopReq = loop; pending = true;
}
void audioStop() { if (!task) return; stopReq = true; loopReq = false; }
