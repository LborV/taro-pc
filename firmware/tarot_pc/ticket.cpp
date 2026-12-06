// Ticket: compose a 384-px 1-bit image from pre-rendered strips on microSD (/print/...),
// then send it to the CSN-A2 over TTL with the verified "segmented" recipe:
//   blank rows -> ESC J n; each ink run gets its own GS v 0, with a pause after the header
//   (the printer drops the first data bytes otherwise -> sideways shift) and a wait after the
//   data so it finishes printing before the next command (no flow control on TTL).
#include "app.h"

#define W_BYTES 48
#define MAX_ROWS 4000

static uint8_t* canvas = nullptr;
static int rows = 0;                   // used height
static volatile bool busy = false;
volatile int ticketProgress = 0;
static uint32_t baud = 19200;

uint32_t printerBaud() { return baud; }
void setPrinterBaud(uint32_t b) { baud = b; prefPutU("baud", b); Serial1.updateBaudRate(b); }

void ticketBegin() {
  canvas = (uint8_t*)ps_malloc(W_BYTES * MAX_ROWS);
  baud = prefGetU("baud", 19200);
  Serial1.setTxBufferSize(2048);
  Serial1.begin(baud, SERIAL_8N1, -1, PIN_PRINTER_TX);
  delay(50);
  Serial1.write(27); Serial1.write('@');    // clears junk from the TX start-up glitch
  logln("printer: " + String(baud) + " baud");
}
bool ticketBusy() { return busy; }

// ---------------- canvas
static void clear() { memset(canvas, 0, W_BYTES * MAX_ROWS); rows = 0; }
static void blit(const uint8_t* src, int w, int h, int x, int y) {
  int sb = (w + 7) / 8;
  for (int r = 0; r < h && y + r < MAX_ROWS; r++) {
    uint8_t* dst = canvas + (y + r) * W_BYTES;
    for (int c = 0; c < w; c++) {
      if (!(src[r * sb + c / 8] & (0x80 >> (c & 7)))) continue;
      int X = x + c; if (X < 0 || X >= 384) continue;
      dst[X >> 3] |= 0x80 >> (X & 7);
    }
  }
  if (y + h > rows) rows = min(y + h, MAX_ROWS);
}
struct Strip { int w = 0, h = 0; uint8_t* d = nullptr; ~Strip() { if (d) free(d); } };
static bool load(const String& path, Strip& s) {
  File f = SD.open(path);
  if (!f) { logln("ticket: missing " + path); return false; }
  uint8_t h[6]; f.read(h, 6);
  if (h[0] != 'T' || h[1] != 'B') { f.close(); return false; }
  s.w = h[2] | (h[3] << 8); s.h = h[4] | (h[5] << 8);
  size_t n = ((s.w + 7) / 8) * s.h;
  s.d = (uint8_t*)ps_malloc(n); f.read(s.d, n); f.close();
  return true;
}
// place a strip at cursor y; align: 0 = left (x=8), 1 = centre; returns new y
static int put(const String& path, int y, int align = 1, int gap = 6, int x = -1) {
  Strip s; if (!load(path, s)) return y;
  if (x < 0) x = align ? (384 - s.w) / 2 : 8;
  blit(s.d, s.w, s.h, x, y);
  return y + s.h + gap;
}
static int hline(int y, int x0 = 40, int x1 = 344, int th = 2) {
  for (int r = 0; r < th; r++) for (int X = x0; X < x1; X++) canvas[(y + r) * W_BYTES + (X >> 3)] |= 0x80 >> (X & 7);
  if (y + th > rows) rows = y + th;
  return y + th + 10;
}
static int date(int y) {                 // "06.12.2026" from digit strips, centred
  String s = todayStr(); if (!s.length()) return y;
  Strip g[11]; bool okAll = true;
  for (int i = 0; i < 10; i++) okAll &= load("/print/common/d" + String(i) + ".tb", g[i]);
  okAll &= load("/print/common/ddot.tb", g[10]);
  if (!okAll) return y;
  int w = 0, h = g[0].h;
  for (char ch : s) w += (ch == '.') ? g[10].w : g[ch - '0'].w;
  int x = (384 - w) / 2;
  for (char ch : s) { Strip& t = (ch == '.') ? g[10] : g[ch - '0']; blit(t.d, t.w, t.h, x, y); x += t.w; }
  return y + h + 10;
}
static String cdir(const Draw& d) { return "/print/" + deckCard(d.card).id + "/"; }

// ---------------- printer
// Feed the UART in small pieces and sleep while its buffer is full. A single big
// Serial1.write() busy-polls the IDF ring buffer for the whole ~12 s a card image takes at
// 19200 baud, starving IDLE0 -> task watchdog reset mid-ticket (found via the core dump).
static void uartOut(const uint8_t* b, size_t n) {
  while (n) {
    size_t k = min(n, (size_t)128);
    while ((size_t)Serial1.availableForWrite() < k) vTaskDelay(1);
    Serial1.write(b, k); b += k; n -= k;
  }
}
static void wr(const uint8_t* b, size_t n, uint32_t pauseMs) {
  uartOut(b, n); Serial1.flush();
  if (pauseMs) delay(pauseMs);
}
static void printTask(void*) {
  uint32_t t0 = millis();
  if (prefGetU("pfx", 1)) audioPlay("/sfx/floppy.wav", true);   // floppy chatter while printing (nvs pfx=0 mutes)
  uint8_t init[] = { 27, '@', 27, '7', 7, 140, 40 };
  wr(init, sizeof init, 100);
  auto blank = [](int y) { const uint8_t* p = canvas + y * W_BYTES; for (int i = 0; i < W_BYTES; i++) if (p[i]) return false; return true; };
  int y = 0, bands = 0;
  while (y < rows) {
    if (blank(y)) {
      int n = 0; while (y < rows && blank(y)) { n++; y++; }
      while (n) { int k = min(n, 255); uint8_t c[] = { 27, 'J', (uint8_t)k }; wr(c, 3, 30 + k * 2); n -= k; }
      continue;
    }
    int y0 = y;
    while (y < rows && !(blank(y) && (y + 1 >= rows || blank(y + 1)))) y++;
    int h = y - y0; bands++;
    uint8_t hdr[] = { 29, 'v', '0', 0, W_BYTES, 0, (uint8_t)(h & 255), (uint8_t)(h >> 8) };
    wr(hdr, 8, 120);
    wr(canvas + y0 * W_BYTES, (size_t)h * W_BYTES, 150 + h * 10);
    ticketProgress = y * 100 / rows;
  }
  uint8_t tail[] = { 27, 'd', 4, 27, '7', 7, 80, 2 };
  wr(tail, sizeof tail, 0);
  audioStop();
  audioPlay("/sfx/beep.wav");
  logln("ticket: " + String(rows) + " rows, " + String(bands) + " bands, " + String(millis() - t0) + " ms");
  ticketProgress = 100;
  busy = false;
  vTaskDelete(nullptr);
}
static bool start() {
  busy = true; ticketProgress = 0;
  xTaskCreatePinnedToCore(printTask, "print", 6144, nullptr, 2, nullptr, 0);
  return true;
}

// ---------------- layouts
static int header(int y) {
  y = put("/print/common/title.tb", y, 1, 4);
  return date(y);
}

bool ticketSingle(const Draw& d) {
  if (busy || !canvas) return false;
  clear(); String c = cdir(d);
  int y = header(4);
  y = put(c + (d.rev ? "art_rev.tb" : "art_up.tb"), y, 1, 10);
  y = put(c + "name.tb", y, 1, 4);
  y = put(d.rev ? "/print/common/pos_rev.tb" : "/print/common/pos_up.tb", y, 1, 8);
  y = put(c + (d.rev ? "rev.tb" : "up.tb"), y, 0, 8);
  y = hline(y);
  y = put(c + "adv.tb", y, 0, 6);
  return start();
}

bool ticketSpread(const Draw d[3]) {          // vertical: morning / day / evening, then the summary
  if (busy || !canvas) return false;
  clear();
  int y = header(4);
  y = put("/print/common/spread.tb", y, 1, 14);
  for (int i = 0; i < 3; i++) {
    String sfx = d[i].rev ? "rev" : "up";
    y = put("/print/common/lbl" + String(i) + ".tb", y, 1, 6);
    y = put(cdir(d[i]) + "mid_" + sfx + ".tb", y, 1, 8);
    y = put(cdir(d[i]) + "name.tb", y, 1, 2);
    y = put(d[i].rev ? "/print/common/pos_rev.tb" : "/print/common/pos_up.tb", y, 1, 6);
    y = put(cdir(d[i]) + "p" + String(i) + "_" + sfx + ".tb", y, 0, 10);
    y = hline(y, 120, 264, 1);
  }
  String tone, dom; spreadSummaryKeys(d, tone, dom);
  y = put("/print/common/sum_title.tb", y, 1, 6);
  y = put("/print/common/sum_" + tone + ".tb", y, 0, 4);
  y = put("/print/common/sum_" + dom + ".tb", y, 0, 8);
  y = hline(y);
  y = put(cdir(d[1]) + "adv.tb", y, 0, 6);
  return start();
}

bool ticketYesNo(const Draw& d) {
  if (busy || !canvas) return false;
  clear(); String c = cdir(d);
  const Card& k = deckCard(d.card);
  String a = d.rev ? k.yesRev : k.yesUp;
  String ans = a == "ДА" ? "yes" : a == "НЕТ" ? "no" : "maybe";
  int y = header(4);
  y = put("/print/common/ask.tb", y, 1, 6);
  y = put("/print/common/ans_" + ans + ".tb", y, 1, 12);
  y = put(c + (d.rev ? "art_rev.tb" : "art_up.tb"), y, 1, 10);
  y = put(c + "name.tb", y, 1, 4);
  y = put(d.rev ? "/print/common/pos_rev.tb" : "/print/common/pos_up.tb", y, 1, 6);
  return start();
}

// framed job file: [u32 len][u16 pause][bytes]...
static String jobPath;
static void jobTask(void*) {
  File f = SD.open(jobPath);
  static uint8_t* b = nullptr; if (!b) b = (uint8_t*)ps_malloc(64 * 1024);
  audioPlay("/sfx/floppy.wav", true);
  while (f && f.available() >= 6) {
    uint8_t h[6]; f.read(h, 6);
    uint32_t len = h[0] | (h[1] << 8) | (h[2] << 16) | ((uint32_t)h[3] << 24); uint16_t pm = h[4] | (h[5] << 8);
    while (len) { size_t k = min((uint32_t)(64 * 1024), len); f.read(b, k); uartOut(b, k); len -= k; }
    Serial1.flush(); if (pm) delay(pm);
  }
  if (f) f.close();
  audioStop(); audioPlay("/sfx/beep.wav");
  ticketProgress = 100; busy = false; vTaskDelete(nullptr);
}
bool ticketRawJob(const String& p) {
  if (busy || !SD.exists(p)) return false;
  busy = true; ticketProgress = 0; jobPath = p;
  xTaskCreatePinnedToCore(jobTask, "job", 6144, nullptr, 2, nullptr, 0);
  return true;
}
