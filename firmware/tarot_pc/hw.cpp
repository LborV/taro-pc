// Hardware helpers: PCF8574 keys, wall clock (NTP + NVS fallback), preferences.
#include "app.h"
#include <Wire.h>
#include <Preferences.h>
#include <sys/time.h>
#include <time.h>

static Preferences prefs;
static bool prefsOpen = false;
static void prefsBegin() { if (!prefsOpen) { prefs.begin("taro"); prefsOpen = true; } }
uint32_t prefGetU(const char* k, uint32_t def) { prefsBegin(); return prefs.getUInt(k, def); }
void prefPutU(const char* k, uint32_t v) { prefsBegin(); prefs.putUInt(k, v); }

// ---------------- keys: P0..P2 -> switch -> GND (active low, PCF weak pull-ups)
static bool pcfOk = false;
static uint8_t raw = 0, stable = 0;
static uint32_t changedAt = 0, lastPoll = 0;

static uint8_t pcfRead() {
  if (Wire.requestFrom(PCF_ADDR, 1) != 1) return 0xFF;
  return Wire.read();
}

bool keysBegin() {
  Wire.begin(PIN_SDA, PIN_SCL, 100000);
  Wire.beginTransmission(PCF_ADDR);
  Wire.write(0xFF);                               // all pins high = inputs
  pcfOk = Wire.endTransmission() == 0;
  logln(String("PCF8574 ") + (pcfOk ? "ok" : "NOT FOUND"));
  if (pcfOk) { raw = stable = (~pcfRead()) & 0x07; }
  return pcfOk;
}

uint8_t keysRaw() { return pcfOk ? ((~pcfRead()) & 0x07) : 0; }

int keysPoll() {
  if (!pcfOk || millis() - lastPoll < 10) return -1;
  lastPoll = millis();
  uint8_t s = (~pcfRead()) & 0x07;
  if (s != raw) { raw = s; changedAt = millis(); }
  if (millis() - changedAt > 25 && stable != raw) {
    uint8_t pressed = raw & ~stable;
    stable = raw;
    for (int i = 0; i < 3; i++) if (pressed & (1 << i)) return i;
  }
  return -1;
}

// ---------------- time: TZ Riga; NTP sets it (net.cpp), NVS keeps the last known value
static uint32_t lastSave = 0;
void timeBegin() {
  setenv("TZ", "EET-2EEST,M3.5.0/3,M10.5.0/4", 1);
  tzset();
  uint32_t saved = prefGetU("epoch", 0);
  if (saved > 1700000000) {
    struct timeval tv = { (time_t)saved, 0 };
    settimeofday(&tv, nullptr);
    logln("time: restored from NVS " + todayStr());
  }
}
bool timeValid() { return time(nullptr) > 1700000000; }
void timeSaveTick() {
  if (!timeValid()) return;
  if (lastSave && millis() - lastSave < 5 * 60 * 1000UL) return;
  lastSave = millis();
  prefPutU("epoch", (uint32_t)time(nullptr));
}
uint32_t todayYmd() {
  time_t t = time(nullptr); struct tm tm; localtime_r(&t, &tm);
  return (tm.tm_year + 1900) * 10000 + (tm.tm_mon + 1) * 100 + tm.tm_mday;
}
String todayStr() {
  if (!timeValid()) return "";
  time_t t = time(nullptr); struct tm tm; localtime_r(&t, &tm);
  char b[16]; snprintf(b, sizeof b, "%02d.%02d.%04d", tm.tm_mday, tm.tm_mon + 1, tm.tm_year + 1900);
  return b;
}
