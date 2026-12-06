// Network: Wi-Fi, NTP, maintenance web page (OTA + files to microSD), dev endpoints.
// Normal boot (dev flag off): connect only to sync the clock, then Wi-Fi off.
// Maintenance (a key held at power-on) or dev flag on: Wi-Fi stays up with the web page.
#include "app.h"
#include <WiFi.h>
#include <WiFiManager.h>
#include <ESPmDNS.h>
#include <WebServer.h>
#include <Update.h>
#include "ota_key.h"

bool maintenance = false;
volatile int netKeyRequest = -1;
static WebServer http(80);
static bool webOn = false, up = false;
static File upFile;
static String upPath;

bool netUp() { return up && WiFi.status() == WL_CONNECTED; }
String netAddr() { return netUp() ? "http://taro-pc.local  (" + WiFi.localIP().toString() + ")" : "нет сети"; }

static bool authed() {
  if (http.header("X-Key") == OTA_KEY || http.arg("key") == OTA_KEY) return true;
  http.send(403, "text/plain", "bad key\n");
  return false;
}

static void ntpSync() {
  configTzTime("EET-2EEST,M3.5.0/3,M10.5.0/4", "pool.ntp.org", "time.google.com");
  for (int i = 0; i < 50 && !timeValid(); i++) delay(100);
  if (time(nullptr) > 1700000000) { prefPutU("epoch", (uint32_t)time(nullptr)); logln("time: NTP " + todayStr()); }
  else logln("time: NTP failed");
}

// ---------------- raw OTA (tools/ota.sh): POST /update, X-Key, body = .bin
static void otaRaw() {
  HTTPRaw& raw = http.raw();
  if (raw.status == RAW_START) {
    if (http.header("X-Key") != OTA_KEY) return;
    uiStatus("обновление прошивки...", C_AMBER);
    Update.begin(UPDATE_SIZE_UNKNOWN);
  } else if (raw.status == RAW_WRITE) {
    if (Update.isRunning()) Update.write(raw.buf, raw.currentSize);
  } else if (raw.status == RAW_END) {
    if (Update.isRunning()) { if (Update.end(true)) logln("OTA ok " + String(raw.totalSize)); else logln(String("OTA fail ") + Update.errorString()); }
  }
}
// ---------------- multipart OTA from the web page
static void otaForm() {
  HTTPUpload& u = http.upload();
  if (u.status == UPLOAD_FILE_START) {
    if (http.arg("key") != OTA_KEY) return;
    uiStatus("обновление прошивки...", C_AMBER);
    Update.begin(UPDATE_SIZE_UNKNOWN);
  } else if (u.status == UPLOAD_FILE_WRITE) {
    if (Update.isRunning()) Update.write(u.buf, u.currentSize);
  } else if (u.status == UPLOAD_FILE_END) {
    if (Update.isRunning()) Update.end(true);
  }
}
static void otaDone() {
  bool ok = !Update.hasError() && Update.isFinished();
  http.send(ok ? 200 : 500, "text/plain", ok ? "OK, rebooting\n" : String("FAIL ") + Update.errorString() + "\n");
  if (ok) { delay(300); ESP.restart(); }
}
// ---------------- files to SD
static void sdRaw() {                       // PUT /sd, X-Key, X-Path
  HTTPRaw& raw = http.raw();
  if (raw.status == RAW_START) {
    if (http.header("X-Key") != OTA_KEY) return;
    upPath = http.header("X-Path");
    int slash = upPath.lastIndexOf('/');
    if (slash > 0) { String dir = upPath.substring(0, slash); String acc;
      for (int i = 1; i <= dir.length(); i++) if (i == dir.length() || dir[i] == '/') { acc = dir.substring(0, i); SD.mkdir(acc); } }
    SD.remove(upPath); upFile = SD.open(upPath, FILE_WRITE);
  } else if (raw.status == RAW_WRITE) { if (upFile) upFile.write(raw.buf, raw.currentSize); }
  else if (raw.status == RAW_END || raw.status == RAW_ABORTED) { if (upFile) { upFile.close(); } }
}
static void sdForm() {                      // multipart: key, dir, file
  HTTPUpload& u = http.upload();
  if (u.status == UPLOAD_FILE_START) {
    if (http.arg("key") != OTA_KEY) return;
    String dir = http.arg("dir"); if (!dir.startsWith("/")) dir = "/" + dir; if (!dir.endsWith("/")) dir += "/";
    SD.mkdir(dir.substring(0, dir.length() - 1));
    upPath = dir + u.filename; SD.remove(upPath); upFile = SD.open(upPath, FILE_WRITE);
  } else if (u.status == UPLOAD_FILE_WRITE) { if (upFile) upFile.write(u.buf, u.currentSize); }
  else if (u.status == UPLOAD_FILE_END) { if (upFile) { upFile.close(); logln("SD: " + upPath + " " + String(u.totalSize)); } }
}
static void listDir(String& o, const String& path, int depth) {
  File d = SD.open(path); if (!d) return;
  for (File f = d.openNextFile(); f; f = d.openNextFile()) {
    String p = path == "/" ? "/" + String(f.name()) : path + "/" + f.name();
    if (f.isDirectory()) { o += p + "/\n"; if (depth < 2) listDir(o, p, depth + 1); }
    else if (depth < 2) o += p + "  " + String(f.size()) + "\n";
    f.close();
  }
}

static const char PAGE[] PROGMEM = R"HTML(<!doctype html><meta charset=utf-8><meta name=viewport content="width=device-width">
<title>Таро-ПК</title><style>body{font:16px monospace;background:#111;color:#fa0;max-width:640px;margin:20px auto;padding:0 10px}
input,button{font:inherit;margin:4px 0}fieldset{border:1px solid #fa0;margin:14px 0}pre{color:#c80;white-space:pre-wrap}</style>
<h2>ТАРО-ПК · обслуживание</h2><pre id=s></pre>
<fieldset><legend>Прошивка (.bin)</legend><form method=post action=/upload-fw enctype=multipart/form-data>
ключ <input name=key type=password><br><input type=file name=f accept=.bin><br><button>Обновить</button></form></fieldset>
<fieldset><legend>Файл на microSD</legend><form method=post action=/upload-sd enctype=multipart/form-data>
ключ <input name=key type=password><br>папка <input name=dir value=/><br><input type=file name=f><br><button>Загрузить</button></form></fieldset>
<p><a href=/files>файлы на карте</a> · <a href=/log>журнал</a></p>
<script>fetch('/status').then(r=>r.text()).then(t=>s.textContent=t)</script>)HTML";

static String statusText() {
  return String("Taro-PC ") + BUILD_ID + "\nip " + WiFi.localIP().toString() + "  rssi " + WiFi.RSSI() +
         "\nuptime " + millis() / 1000 + " s\ndate " + todayStr() + "\ncards " + deckSize() +
         "\nprinter " + printerBaud() + " baud" + (ticketBusy() ? " (printing)" : "") +
         "\nmode " + (maintenance ? "maintenance" : "normal") + ", dev wifi " + prefGetU("dev", 1) + "\n";
}

static void webBegin() {
  const char* hdrs[] = { "X-Key", "X-Path" }; http.collectHeaders(hdrs, 2);
  http.on("/", []() { http.send_P(200, "text/html; charset=utf-8", PAGE); });
  http.on("/status", []() { http.send(200, "text/plain; charset=utf-8", statusText()); });
  http.on("/log", []() { http.send(200, "text/plain; charset=utf-8", logText()); });
  http.on("/files", []() { String o; listDir(o, "/", 0); http.send(200, "text/plain; charset=utf-8", o); });
  http.on("/update", HTTP_POST, otaDone, otaRaw);
  http.on("/upload-fw", HTTP_POST, otaDone, otaForm);
  http.on("/sd", HTTP_PUT, []() { if (!authed()) return; http.send(200, "text/plain", "ok\n"); }, sdRaw);
  http.on("/upload-sd", HTTP_POST, []() { http.sendHeader("Location", "/files"); http.send(303); }, sdForm);
  http.on("/press", []() { if (!authed()) return; netKeyRequest = http.arg("k").toInt(); http.send(200, "text/plain", "ok\n"); });
  http.on("/baud", []() { if (!authed()) return; uint32_t b = http.arg("b").toInt(); if (b) setPrinterBaud(b); http.send(200, "text/plain", String(printerBaud()) + "\n"); });
  http.on("/print", []() { if (!authed()) return; Serial1.print(http.arg("t") + "\n\n\n"); http.send(200, "text/plain", "printed\n"); });
  http.on("/job", []() { if (!authed()) return; bool ok = ticketRawJob(http.arg("p")); http.send(ok ? 200 : 409, "text/plain", ok ? "started\n" : "refused\n"); });
  http.on("/reload", []() { if (!authed()) return; deckLoad(); http.send(200, "text/plain", String(deckSize()) + " cards\n"); });
  http.on("/dev", []() { if (!authed()) return; if (http.hasArg("on")) prefPutU("dev", http.arg("on").toInt()); http.send(200, "text/plain", String(prefGetU("dev", 1)) + "\n"); });
  http.on("/pfx", []() { if (!authed()) return; if (http.hasArg("on")) prefPutU("pfx", http.arg("on").toInt()); http.send(200, "text/plain", String(prefGetU("pfx", 0)) + "\n"); });
  http.on("/exp", []() { if (!authed()) return; if (http.hasArg("m")) prefPutU("exp", http.arg("m").toInt()); http.send(200, "text/plain", String(prefGetU("exp", 0)) + "\n"); });
  http.on("/nvs", []() { if (!authed()) return; String k = http.arg("k"); if (http.hasArg("v")) prefPutU(k.c_str(), http.arg("v").toInt()); http.send(200, "text/plain", k + "=" + String(prefGetU(k.c_str(), 0)) + "\n"); });
  http.on("/reboot", []() { if (!authed()) return; http.send(200, "text/plain", "rebooting\n"); delay(200); ESP.restart(); });
  http.onNotFound([]() { http.send(404, "text/plain", "not found\n"); });
  http.begin();
  MDNS.begin("taro-pc"); MDNS.addService("http", "tcp", 80);
  webOn = true;
  logln("web: " + netAddr());
}

void netBegin(bool maint) {
  maintenance = maint;
  bool stay = maint || prefGetU("dev", 1);
  WiFi.setHostname("taro-pc");
  WiFi.mode(WIFI_STA);
  if (maint) {
    uiBiosLine("Wi-Fi: обслуживание...");
    WiFiManager wm; wm.setConnectTimeout(15); wm.setConfigPortalTimeout(600);
    wm.setAPCallback([](WiFiManager*) { uiMaintenance("сеть Taro-PC-setup → 192.168.4.1"); });
    up = wm.autoConnect("Taro-PC-setup");
  } else {
    WiFi.begin();                                    // stored credentials
    for (int i = 0; i < 80 && WiFi.status() != WL_CONNECTED; i++) { delay(100); uiBiosProgress(40 + i / 2); }
    up = WiFi.status() == WL_CONNECTED;
  }
  uiBiosLine(up ? "Wi-Fi: " + WiFi.SSID() : String("Wi-Fi: нет сети"), up);
  if (up) ntpSync();
  uiBiosLine(timeValid() ? "Дата: " + todayStr() : String("Дата: неизвестна"), timeValid());
  if (up && stay) webBegin();
  else if (up) { WiFi.disconnect(true); WiFi.mode(WIFI_OFF); up = false; logln("wifi off"); }
}

void netLoop() { if (webOn) http.handleClient(); }
