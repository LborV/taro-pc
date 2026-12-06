// Screen: amber monochrome window "OS" on the 800x480 RGB panel (LovyanGFX, partial redraws only).
#include "app.h"
#include "display.h"
#include <U8g2lib.h>   // only for the Cyrillic pixel fonts

static LGFX lcd;
static LGFX_Sprite card(&lcd);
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
void uiPressKey() {
  lcd.fillRect(COLX, 170, TW, 260, C_BG);
  text("Нажми клавишу:", COLX, 190, &F_UNI, 2, C_AMBER);
  text("[1]  одна карта", COLX + 10, 250, &F_BODY, 1, C_AMBER);
  text("[2]  расклад на день", COLX + 10, 280, &F_BODY, 1, C_AMBER);
  text("[3]  да / нет", COLX + 10, 310, &F_BODY, 1, C_AMBER);
  state = S_IDLE; lastBlink = 0;
}

void uiShowSingle(const Draw& d) {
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

void uiShowSpread(const Draw d[3]) {
  window("TAROT.SYS - расклад на день " + todayStr());
  const char* lbl[3] = { "утро", "день", "вечер" };
  const float z = 0.6f; int cw = CW * z, ch = CH * z;
  for (int i = 0; i < 3; i++) {
    int colx = WX + 20 + i * 256, x = colx + (236 - cw) / 2, y = 44;
    loadCard(deckCard(d[i].card).id);
    lcd.drawRect(x - 2, y - 2, cw + 4, ch + 4, C_DIM);
    revealCard(x, y, d[i].rev, z, 12);
    int ty = y + ch + 8;
    text(lbl[i], colx + 118, ty, &F_BODY, 1, C_DIM, top_center); ty += 22;
    for (auto& l : wrap(deckCard(d[i].card).name, &F_BODY, 1, 230)) { text(l, colx + 118, ty, &F_BODY, 1, C_AMBER, top_center); ty += 22; }
    text(d[i].rev ? deckCard(d[i].card).keyRev : deckCard(d[i].card).keyUp, colx + 118, ty, &F_BODY, 1, C_WHITE, top_center);
  }
  lcd.drawFastHLine(WX + 20, 392, WW - 40, C_DIM);
  typeText("Совет дня: " + deckCard(d[1].card).advice, WX + 24, 404, WW - 48, C_WHITE, 22, 4);
  state = S_CARD;
}

void uiShowYesNo(const Draw& d) {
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
  if (state == S_IDLE && millis() - lastBlink > 600) {
    lastBlink = millis(); blinkOn = !blinkOn;
    lcd.fillRect(COLX + 230, 192, 16, 30, blinkOn ? C_AMBER : C_BG);   // blinking cursor
  }
  if (ticketBusy()) uiPrintProgress(ticketProgress); else if (shownPct >= 0) uiPrintProgress(-1);
}
