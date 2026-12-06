#pragma once
// Taro-PC firmware — shared declarations.
#include <Arduino.h>
#include <FS.h>
#include <SD.h>
#include <vector>

#ifndef BUILD_ID
#define BUILD_ID "dev"
#endif

// ---------------- pins (CrowPanel 5.0" DIS07050H)
#define PIN_PRINTER_TX 38          // GPIO_D, yellow wire -> printer RXD
#define PIN_SDA 19
#define PIN_SCL 20
#define PIN_SD_SCK 12
#define PIN_SD_MISO 13
#define PIN_SD_MOSI 11
#define PIN_SD_CS 10
#define PIN_I2S_BCLK 42
#define PIN_I2S_LRCK 18
#define PIN_I2S_DOUT 17
#define PCF_ADDR 0x20

// ---------------- colours (RGB565): amber monochrome "OS"
#define C_BG     0x0841
#define C_AMBER  0xFD20
#define C_DIM    0x8A00
#define C_DARK   0x3100
#define C_WHITE  0xFFFF
#define C_RED    0xF800
#define C_GREEN  0x07E0

// ---------------- log (log.cpp)
void logln(const String& s);
String logText();

// ---------------- deck (deck.cpp)
struct Card {
  String id, num, name, up, rev, keyUp, keyRev, advice, yesUp, yesRev;
};
struct Draw { int card; bool rev; };
bool deckLoad();                       // /cards.tsv
int deckSize();
const Card& deckCard(int i);
Draw deckRandom();
void deckSpread(uint32_t yyyymmdd, Draw out[3]);
String drawTitle(const Draw& d);       // "XIX · СОЛНЦЕ"
String periodText(int pos, const Draw& d);          // "Утром тебя ждёт: ..."
String spreadSummary(const Draw d[3]);
void spreadSummaryKeys(const Draw d[3], String& tone, String& dom);

// ---------------- hw (hw.cpp): keys, time, NVS
bool keysBegin();
int keysPoll();                        // returns key index 0..2 on press, -1 otherwise
uint8_t keysRaw();                     // bitmask of currently held keys
void timeBegin();                      // restore from NVS
void timeSaveTick();                   // call from loop; saves every 5 min
bool timeValid();
uint32_t todayYmd();                   // 20261206
String todayStr();                     // "06.12.2026"
uint32_t prefGetU(const char* k, uint32_t def);
void prefPutU(const char* k, uint32_t v);

// ---------------- net (net.cpp)
extern bool maintenance;
void netBegin(bool maint);             // connect / portal / NTP / web
void netLoop();
bool netUp();
String netAddr();
extern volatile int netKeyRequest;     // set by /press?k=, consumed by main loop

// ---------------- audio (audio.cpp)
void audioBegin();
void audioPlay(const char* path, bool loop = false);
void audioStop();

// ---------------- ticket (ticket.cpp)
void ticketBegin();
bool ticketBusy();
bool ticketSingle(const Draw& d);
bool ticketSpread(const Draw d[3]);
bool ticketYesNo(const Draw& d);
bool ticketRawJob(const String& sdPath);   // pre-built framed job file
extern volatile int ticketProgress;    // 0..100 while printing
uint32_t printerBaud();
void setPrinterBaud(uint32_t b);

// ---------------- ui (ui.cpp)
void uiBegin();
void uiSplash();
void uiBiosLine(const String& s, bool ok = false);
void uiBiosProgress(int pct);
void uiPressKey();
void uiShowSingle(const Draw& d);
void uiShowSpread(const Draw d[3]);
void uiShowYesNo(const Draw& d);
void uiStatus(const String& s, uint16_t col = C_DIM);
void uiPrintProgress(int pct);         // bottom bar while printing, pct<0 hides
void uiMaintenance(const String& addr);
void uiLoop();
bool uiShowing();                      // a reading is on screen (waits for any key)
