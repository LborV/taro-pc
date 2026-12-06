// Screen: amber monochrome window "OS" on the 800x480 RGB panel (LovyanGFX, partial redraws only).
#include "app.h"
#include "display.h"
#include <U8g2lib.h>   // only for the Cyrillic pixel fonts

static LGFX lcd;
static LGFX_Sprite card(&lcd);
static LGFX_Sprite face(&lcd);   // second side of the spinning card
static LGFX_Sprite stage(&lcd);  // off-screen compose buffer (no flicker)
static uint32_t idleSince = 0, spinT0 = 0; static int faceIdx = -1;
static const lgfx::U8g2font F_BODY(u8g2_font_10x20_t_cyrillic);
static const lgfx::U8g2font F_UNI(u8g2_font_unifont_t_cyrillic);

// layout
static const int WX = 8, WY = 8, WW = 784, WH = 436;   // window
static const int CX = 24, CY = 42, CW = 240, CH = 400;   // card slot
static const int COLX = 290, TW = 480;                     // text column
static int biosY = 0;
static enum { S_BOOT, S_IDLE, S_CARD, S_MAINT } state = S_BOOT;
static uint32_t lastBlink = 0; static bool blinkOn = false;
static int shownPct = -1;
static int spreadPage = -1;   // spread screen page 0..3, -1 = not on the spread

static String ascii(const String& s) {          // the pixel fonts lack a few typographic glyphs
  String o = s; o.replace("—", "-"); o.replace("…", "..."); o.replace("«", "\""); o.replace("»", "\""); o.replace("·", "*");
  return o;
}
static void text(const String& s, int x, int y, const lgfx::IFont* f, int size, uint16_t col, uint8_t datum = top_left) {
  lcd.setFont(f); lcd.setTextSize(size); lcd.setTextColor(col); lcd.setTextDatum(datum); lcd.drawString(ascii(s), x, y);
}
static std::vector<String> wrap(const String& s, const lgfx::IFont* f, int size, int maxw) {
  lcd.setFont(f); lcd.setTextSize(size);
  std::vector<String> out; String line, word, src = ascii(s) + " ";
  for (int i = 0; i < (int)src.length(); i++) {
    char ch = src[i];
    if (ch == ' ') {
      String t = line.length() ? line + " " + word : word;
      if (lcd.textWidth(t) > maxw && line.length()) { out.push_back(line); line = word; } else line = t;
      word = "";
    } else word += ch;
  }
  if (line.length()) out.push_back(line);
  return out;
}
static int typeText(const String& s, int x, int y, int maxw, uint16_t col, int lineH = 24, int msPerChar = 6) {
  for (auto& l : wrap(s, &F_BODY, 1, maxw)) {
    lcd.setFont(&F_BODY); lcd.setTextSize(1); lcd.setTextColor(col); lcd.setTextDatum(top_left);
    String part; int cx = x;
    // draw char by char (UTF-8 aware) for the "typing" effect
    for (int i = 0; i < (int)l.length();) {
      int n = 1; uint8_t c = l[i]; if (c >= 0xF0) n = 4; else if (c >= 0xE0) n = 3; else if (c >= 0xC0) n = 2;
      String ch = l.substring(i, i + n); i += n;
      lcd.drawString(ch, cx, y); cx += lcd.textWidth(ch);
      if (msPerChar) delay(msPerChar);
    }
    y += lineH;
  }
  return y;
}

static void window(const String& title) {
  lcd.fillRect(WX, WY, WW, WH, C_BG);
  lcd.drawRect(WX, WY, WW, WH, C_AMBER); lcd.drawRect(WX + 1, WY + 1, WW - 2, WH - 2, C_AMBER);
  for (int y = WY + 6; y < WY + 26; y += 3) lcd.drawFastHLine(WX + 6, y, WW - 12, C_DIM);   // striped title bar
  lcd.setFont(&F_UNI); lcd.setTextSize(1);
  int tw = lcd.textWidth(ascii(title)) + 24;
  lcd.fillRect(WX + (WW - tw) / 2, WY + 4, tw, 22, C_BG);
  text(title, WX + WW / 2, WY + 15, &F_UNI, 1, C_AMBER, middle_center);
  lcd.fillRect(WX + 10, WY + 6, 18, 18, C_BG); lcd.drawRect(WX + 10, WY + 6, 18, 18, C_AMBER);     // close box
  lcd.drawFastHLine(WX, WY + 30, WW, C_AMBER);
}
static void cardFrame() { lcd.drawRect(CX - 3, CY - 3, CW + 6, CH + 6, C_DIM); }

// load /img/<id>.png (240x400) into the sprite (PSRAM) before animating
static bool loadCard(const String& id) {
  if (!card.getBuffer()) { card.setPsram(true); card.setColorDepth(16); card.createSprite(CW, CH); }
  card.fillSprite(C_BG);
  String p = "/img/" + id + ".png";
  if (!SD.exists(p)) { card.drawRect(0, 0, CW, CH, C_AMBER); card.setFont(&F_UNI); card.setTextColor(C_AMBER); card.drawString(id, 10, 10); return false; }
  return card.drawPngFile(SD, p.c_str(), 0, 0);
}
static void revealCard(int x, int y, bool rev, float zoom = 1.0f, int steps = 20) {   // wipe from the top
  int w = CW * zoom, h = CH * zoom;
  for (int i = 1; i <= steps; i++) {
    lcd.setClipRect(x, y, w, h * i / steps);
    card.pushRotateZoom(&lcd, x + w / 2.0f, y + h / 2.0f, rev ? 180 : 0, zoom, zoom);
    lcd.clearClipRect();
    delay(12);
  }
}

void uiBegin() {
  lcd.init(); lcd.setBrightness(210); lcd.fillScreen(C_BG);
}

void uiStatus(const String& s, uint16_t col) {
  lcd.fillRect(0, 450, 800, 30, C_BG);
  text(s, 14, 465, &F_UNI, 1, col, middle_left);
  shownPct = -1;
}
void uiPrintProgress(int pct) {
  if (pct == shownPct) return; shownPct = pct;
  int x = 520, y = 456, w = 266, h = 18;
  if (pct < 0) { lcd.fillRect(x, y, w, h, C_BG); return; }
  lcd.drawRect(x, y, w, h, C_AMBER);
  int fw = (w - 4) * pct / 100;
  for (int i = 0; i < w - 4; i += 6) lcd.fillRect(x + 2 + i, y + 2, 4, h - 4, i < fw ? C_AMBER : C_BG);
}

void uiSplash() {
  window("TAROT.SYS");
  if (loadCard("back")) card.pushSprite(CX, CY);
  cardFrame();
  text("ТАРО-ПК", COLX, 70, &F_UNI, 3, C_AMBER);
  text("гадальный компьютер * 1986", COLX, 130, &F_BODY, 1, C_DIM);
  lcd.drawFastHLine(COLX, 160, TW, C_DIM);
  biosY = 176;
  state = S_BOOT;
}
void uiBiosLine(const String& s, bool ok) {
  if (biosY > 380) { lcd.fillRect(COLX, 170, TW, 220, C_BG); biosY = 176; }
  typeText(s, COLX, biosY, TW - 60, C_AMBER, 24, 4);
  if (ok) text("OK", COLX + TW - 10, biosY, &F_BODY, 1, C_GREEN, top_right);
  biosY += 26;
}
void uiBiosProgress(int pct) {
  pct = constrain(pct, 0, 100);
  int x = COLX, y = 404, w = TW - 10, h = 16;
  lcd.drawRect(x, y, w, h, C_DIM);
  lcd.fillRect(x + 2, y + 2, (w - 4) * pct / 100, h - 4, C_AMBER);
}
static const int SZ_W = 168, SZ_H = 280, SX = 400, SY = 250;   // spinning card: centre and size (0.7 zoom)
static void loadFace() {
  if (!face.getBuffer()) { face.setPsram(true); face.setColorDepth(16); face.createSprite(CW, CH); }
  face.fillSprite(C_BG);
  if (!deckSize()) return;
  faceIdx = esp_random() % deckSize();
  String p = "/img/" + deckCard(faceIdx).id + ".png";
  if (SD.exists(p)) face.drawPngFile(SD, p.c_str(), 0, 0);
}
void uiPressKey() {
  spreadPage = -1;
  lcd.fillRect(WX, WY, WW, WH, C_BG);
  window("TAROT.SYS");
  text("ТАРО-ПК", 400, 52, &F_UNI, 2, C_AMBER, top_center);
  loadCard("back"); loadFace();
  if (!stage.getBuffer()) { stage.setPsram(true); stage.setColorDepth(16); stage.createSprite(SZ_W + 8, SZ_H + 8); }
  const char* lbl[3] = { "[1] одна карта", "[2] расклад на день", "[3] да / нет" };
  for (int i = 0; i < 3; i++) text(lbl[i], 140 + i * 260, 412, &F_BODY, 1, C_AMBER, top_center);
  text("нажми клавишу", 400, 96, &F_BODY, 1, C_DIM, top_center);
  state = S_IDLE; lastBlink = 0; spinT0 = millis(); idleSince = millis();
}
static void spinFrame() {
  float t = (millis() - spinT0) / 1000.0f;
  float a = t * 1.1f;                              // radians; one half-turn every ~2.9 s
  float c = cosf(a);
  bool back = c >= 0;
  if (!back && faceIdx < 0) back = true;
  static bool lastBack = true;
  if (back && !lastBack) loadFace();              // new face each time the back comes round
  lastBack = back;
  float sx = fabsf(c) * 0.7f; if (sx < 0.02f) sx = 0.02f;
  stage.fillSprite(C_BG);
  (back ? card : face).pushRotateZoom(&stage, stage.width() / 2.0f, stage.height() / 2.0f, 0, sx, 0.7f);
  int bw = (int)(SZ_W * fabsf(c)) + 2;            // thin edge so the card has thickness when edge-on
  stage.drawRect(stage.width() / 2 - bw / 2 - 1, 3, bw + 2, SZ_H + 2, C_DIM);
  stage.pushSprite(SX - stage.width() / 2, SY - stage.height() / 2);
}
void uiShowSingle(const Draw& d) {
  spreadPage = -1;
  idleSince = millis();
  const Card& c = deckCard(d.card);
  window("TAROT.SYS - одна карта");
  loadCard(c.id); cardFrame(); revealCard(CX, CY, d.rev);
  int y = 50;
  for (auto& l : wrap(drawTitle(d), &F_UNI, 2, TW)) { text(l, COLX, y, &F_UNI, 2, C_AMBER); y += 36; }
  text(d.rev ? "перевёрнутое положение" : "прямое положение", COLX, y, &F_BODY, 1, C_DIM); y += 36;
  y = typeText(d.rev ? c.rev : c.up, COLX, y, TW, C_AMBER);
  y += 14; lcd.drawFastHLine(COLX, y, TW, C_DIM); y += 14;
  typeText("Совет дня: " + c.advice, COLX, y, TW, C_WHITE);
  state = S_CARD;
}

// Spread on screen: one big page per period (morning / day / evening), then an overview with the
// three cards and the day summary. Pages advance on their own (keys are locked while printing anyway).
static Draw spreadD[3]; static uint32_t pageT0 = 0;
static const uint32_t PAGE_MS = 16000;
static void spreadPeriodPage(int i) {
  const char* lbl[3] = { "УТРО", "ДЕНЬ", "ВЕЧЕР" };
  const Draw& d = spreadD[i];
  window(String("TAROT.SYS - расклад на день ") + todayStr() + "  " + (i + 1) + "/4");
  loadCard(deckCard(d.card).id); cardFrame(); revealCard(CX, CY, d.rev);
  text(lbl[i], COLX, 46, &F_UNI, 3, C_AMBER);
  int y = 104;
  for (auto& l : wrap(drawTitle(d), &F_UNI, 2, TW)) { text(l, COLX, y, &F_UNI, 2, C_AMBER); y += 36; }
  text(d.rev ? "перевёрнутое положение" : "прямое положение", COLX, y, &F_BODY, 1, C_DIM); y += 34;
  typeText(periodText(i, d), COLX, y, TW, C_WHITE, 26);
}
static void spreadOverview() {
  window("TAROT.SYS - расклад на день " + todayStr() + "  4/4");
  const char* lbl[3] = { "УТРО", "ДЕНЬ", "ВЕЧЕР" };
  const float z = 0.5f; int cw = CW * z, ch = CH * z;        // 120x200
  for (int i = 0; i < 3; i++) {
    int colx = WX + 20 + i * 256, x = colx + (236 - cw) / 2, y = 40;
    loadCard(deckCard(spreadD[i].card).id);
    lcd.drawRect(x - 2, y - 2, cw + 4, ch + 4, C_DIM);
    revealCard(x, y, spreadD[i].rev, z, 10);
    text(lbl[i], colx + 118, y + ch + 6, &F_BODY, 1, C_DIM, top_center);
    text(deckCard(spreadD[i].card).name, colx + 118, y + ch + 28, &F_BODY, 1, C_AMBER, top_center);
  }
  lcd.drawFastHLine(WX + 20, 296, WW - 40, C_DIM);
  text("ИТОГ ДНЯ", WX + 24, 304, &F_UNI, 1, C_AMBER);
  typeText(spreadSummary(spreadD), WX + 24, 328, WW - 48, C_WHITE, 24, 3);
}
void uiShowSpread(const Draw d[3]) {
  idleSince = millis();
  for (int i = 0; i < 3; i++) spreadD[i] = d[i];
  spreadPage = 0; spreadPeriodPage(0); pageT0 = millis();
  state = S_CARD;
}
static void spreadTick() {
  if (state != S_CARD || spreadPage < 0 || spreadPage >= 3 || millis() - pageT0 < PAGE_MS) return;
  spreadPage++;
  if (spreadPage < 3) spreadPeriodPage(spreadPage); else spreadOverview();
  pageT0 = millis();
}

void uiShowYesNo(const Draw& d) {
  spreadPage = -1;
  idleSince = millis();
  const Card& c = deckCard(d.card);
  String a = d.rev ? c.yesRev : c.yesUp;
  window("TAROT.SYS - да / нет");
  loadCard(c.id); cardFrame(); revealCard(CX, CY, d.rev);
  text("Ответ карт:", COLX, 70, &F_UNI, 2, C_DIM);
  for (int i = 0; i < 6; i++) {           // blink in
    text(a, COLX + TW / 2, 200, &F_UNI, 5, (i & 1) ? C_BG : C_AMBER, middle_center); delay(120);
  }
  text(a, COLX + TW / 2, 200, &F_UNI, 5, C_AMBER, middle_center);
  int y = 290;
  for (auto& l : wrap(drawTitle(d), &F_UNI, 1, TW)) { text(l, COLX, y, &F_UNI, 1, C_AMBER); y += 22; }
  text(d.rev ? "перевёрнутое положение" : "прямое положение", COLX, y + 4, &F_BODY, 1, C_DIM);
  state = S_CARD;
}

void uiMaintenance(const String& addr) {
  window("TAROT.SYS - обслуживание");
  text("Режим обслуживания", COLX - 250, 80, &F_UNI, 2, C_AMBER);
  typeText("Открой в браузере на телефоне или компьютере:", COLX - 250, 150, 700, C_DIM, 24, 0);
  text(addr, COLX - 250, 190, &F_BODY, 1, C_WHITE);
  typeText("Там можно обновить прошивку и загрузить файлы на карту памяти. Клавиши работают как обычно.", COLX - 250, 240, 700, C_DIM, 24, 0);
  state = S_MAINT;
}

void uiLoop() {
  static uint32_t lastFrame = 0;
  if (state == S_IDLE && !ticketBusy() && millis() - lastFrame > 40) { lastFrame = millis(); spinFrame(); }   // no SD/PSRAM-heavy animation while printing
  spreadTick();
  if (ticketBusy()) uiPrintProgress(ticketProgress); else if (shownPct >= 0) uiPrintProgress(-1);
}
void uiTouch() { idleSince = millis(); }
bool uiShowing() { return state == S_CARD; }
