// Taro-PC — tarot fortune-telling computer (CrowPanel 5" ESP32-S3 + CSN-A2 thermal printer).
// Cycle: key -> click -> card on screen (animated) + ticket printed (floppy chatter) -> beep.
//   key 1: one random card (~30 % reversed)
//   key 2: spread for the day (morning / day / evening), seeded by the date: re-press prints a copy
//   key 3: yes / no from one card
// Hold any key at power-on -> maintenance mode (Wi-Fi web page: OTA + files to microSD).
// Data on microSD is produced by tools/prepare.py (cards.tsv, img/, print/, sfx/).
#include "app.h"
#include <SPI.h>
#include <esp_psram.h>
#include <esp_core_dump.h>

static bool sdOk = false;
#define ANYKEY "нажми любую клавишу - вернуться в меню"
static String idleStatus() { return netUp() ? netAddr() : (timeValid() ? todayStr() : String("")); }

static void doKey(int k) {
  if (ticketBusy()) { uiStatus("идёт печать - клавиши заработают после билетика", C_AMBER); return; }
  if (uiShowing()) { audioPlay("/sfx/click.wav"); uiPressKey(); uiStatus(idleStatus(), C_DIM); return; }
  if (!deckSize()) { uiStatus("нет колоды на карте памяти", C_RED); return; }
  audioPlay("/sfx/click.wav");
  logln("key " + String(k + 1));
  uint32_t exp = prefGetU("exp", 0);              // debug: bit0 = skip screen, bit1 = skip printing
  bool ui = !(exp & 1), pr = !(exp & 2);
  if (k == 0) { Draw d = deckRandom(); if (pr) ticketSingle(d); if (ui) uiShowSingle(d); }
  else if (k == 1) {
    Draw d[3]; deckSpread(timeValid() ? todayYmd() : 19860101, d);
    if (pr) ticketSpread(d); if (ui) uiShowSpread(d);
  } else { Draw d = deckRandom(); if (pr) ticketYesNo(d); if (ui) uiShowYesNo(d); }
  uiStatus(ticketBusy() ? "печатаю билетик... клавиши отключены" : ANYKEY, C_AMBER);
}

void setup() {
  Serial.begin(115200);
  const char* rr[] = { "unknown", "poweron", "ext", "sw", "panic", "int_wdt", "task_wdt", "wdt", "deepsleep", "brownout", "sdio" };
  int r = esp_reset_reason();
  logln(String("reset reason: ") + (r >= 0 && r <= 10 ? rr[r] : "?"));
  {
    static esp_core_dump_summary_t cs;
    if (esp_core_dump_image_check() == ESP_OK && esp_core_dump_get_summary(&cs) == ESP_OK) {
      String bt;
      for (int i = 0; i < (int)cs.exc_bt_info.depth && i < 16; i++) bt += " 0x" + String(cs.exc_bt_info.bt[i], HEX);
      logln(String("coredump: task ") + cs.exc_task + " pc 0x" + String(cs.exc_pc, HEX) + " bt" + bt);
      esp_core_dump_image_erase();
    }
  }
  uiBegin();
  SPI.begin(PIN_SD_SCK, PIN_SD_MISO, PIN_SD_MOSI, PIN_SD_CS);
  sdOk = SD.begin(PIN_SD_CS, SPI, 20000000);
  uiSplash();
  timeBegin();
  keysBegin();
  bool maint = keysRaw() != 0;
  if (prefGetU("aud", 1)) audioBegin(); else logln("audio: disabled (nvs aud=0)");
  audioPlay("/sfx/floppy.wav", true);

  uiBiosLine("ТАРО-ПК BIOS v1.0  " BUILD_ID);
  uiBiosLine("Проверка памяти... " + String(esp_psram_get_size() / 1024) + " КБ", true);
  uiBiosProgress(10);
  uiBiosLine(sdOk ? "Карта памяти: " + String((uint32_t)(SD.cardSize() / 1048576)) + " МБ" : String("Карта памяти: НЕТ"), sdOk);
  uiBiosProgress(20);
  bool deck = sdOk && deckLoad();
  uiBiosLine("Загрузка TAROT.SYS... " + String(deckSize()) + " карт", deck);
  uiBiosProgress(35);
  ticketBegin();
  netBegin(maint);
  uiBiosProgress(100);
  audioStop();
  audioPlay("/sfx/chord.wav");
  delay(400);
  if (maint) uiMaintenance(netAddr());
  else uiPressKey();
  uiStatus(netUp() ? netAddr() : (timeValid() ? todayStr() : String("")), C_DIM);
  logln("ready");
}

void loop() {
  netLoop();
  int k = keysPoll();
  if (k < 0 && netKeyRequest >= 0) { k = netKeyRequest; netKeyRequest = -1; }
  if (k >= 0 && k < 3) doKey(k);
  static bool wasBusy = false;
  if (wasBusy && !ticketBusy()) { if (uiShowing()) uiStatus(ANYKEY, C_AMBER); else uiStatus(idleStatus(), C_DIM); }
  wasBusy = ticketBusy();
  timeSaveTick();
  uiLoop();
  delay(2);
}
