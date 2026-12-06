// Taro-PC base firmware: Wi-Fi (WiFiManager portal "Taro-PC-setup"), mDNS taro-pc.local,
// HTTP OTA + remote log + printer test, so the panel can live on the PSU without the laptop.
//   GET  /            status
//   GET  /log         recent log lines
//   POST /update      raw .bin body, header X-Key: <OTA_KEY>  -> flash + reboot
//   GET  /print?t=..  print a text line on the thermal printer (key required)
//   GET  /reboot      (key required)
#include <WiFi.h>
#include <WiFiManager.h>
#include <ESPmDNS.h>
#include <WebServer.h>
#include <Update.h>
#include "ota_key.h"
#include <Preferences.h>
#include <Wire.h>
#include <SPI.h>
#include <SD.h>
#include "display.h"
#include "splash_text.h"

#define PRINTER_TX 38
#define PRINTER_BAUD_DEFAULT 19200
uint32_t printerBaud=PRINTER_BAUD_DEFAULT;
Preferences prefs;
#ifndef BUILD_ID
#define BUILD_ID "dev"
#endif
#define FW_VERSION BUILD_ID

WebServer http(80);
LGFX lcd;
const uint16_t BG=0x0841, AMBER=0xFD20, DIM=0x8410, GREEN=0x07E0;
void status(const String& s, uint16_t col=DIM){             // bottom status line
  lcd.fillRect(0,440,800,40,BG); lcd.setFont(&fonts::FreeMono12pt7b); lcd.setTextColor(col,BG);
  lcd.setTextDatum(middle_center); lcd.drawString(s,400,458);
}
// ---- keys: PCF8574 @0x20 on the panel I2C (SDA IO19, SCL IO20); P0..P2 -> key -> GND (active low)
#define PCF_ADDR 0x20
bool pcfOk=false; uint8_t keyState=0, keyStable=0; uint32_t keyChanged=0; uint32_t pressCount[3]={0,0,0};
const uint8_t* KLBL[3]={K0,K1,K2}; const uint16_t KW[3]={K0_W,K1_W,K2_W}, KH[3]={K0_H,K1_H,K2_H};
void drawKey(int i, bool down){
  int w=220,h=70,x=40+i*250,y=320;
  uint16_t fg = down ? BG : AMBER, bg = down ? AMBER : BG;
  lcd.fillRoundRect(x,y,w,h,10,bg); lcd.drawRoundRect(x,y,w,h,10,AMBER); lcd.drawRoundRect(x+1,y+1,w-2,h-2,9,AMBER);
  lcd.drawBitmap(x+(w-KW[i])/2, y+(h-KH[i])/2, KLBL[i], KW[i], KH[i], fg);
  lcd.setFont(&fonts::FreeMono9pt7b); lcd.setTextColor(down?BG:DIM, bg); lcd.setTextDatum(bottom_right);
  lcd.drawString(String(pressCount[i]), x+w-8, y+h-4);
}
uint8_t pcfRead(){ if(Wire.requestFrom(PCF_ADDR,1)!=1) return 0xFF; return Wire.read(); }
void keysSetup(){
  Wire.begin(19,20,100000);
  String found; for(uint8_t a=1;a<127;a++){ Wire.beginTransmission(a); if(Wire.endTransmission()==0) found += " 0x" + String(a,HEX); }
  logln("I2C:" + (found.length()?found:String(" none")));
  Wire.beginTransmission(PCF_ADDR); Wire.write(0xFF); pcfOk = Wire.endTransmission()==0;   // all pins = inputs (weak pull-up)
  logln(String("PCF8574 ") + (pcfOk?"ok":"NOT FOUND"));
  for(int i=0;i<3;i++) drawKey(i,false);
  if(!pcfOk){ lcd.setFont(&fonts::FreeMono12pt7b); lcd.setTextColor(0xF800,BG); lcd.setTextDatum(middle_center); lcd.drawString("PCF8574 not found",400,410); }
}
void keysLoop(){
  static uint32_t last=0; if(!pcfOk || millis()-last<10) return; last=millis();
  uint8_t s = (~pcfRead()) & 0x07;                       // 1 = pressed
  if(s!=keyState){ keyState=s; keyChanged=millis(); }
  if(millis()-keyChanged>25 && keyStable!=keyState){      // debounced change
    uint8_t diff=keyStable^keyState; keyStable=keyState;
    for(int i=0;i<3;i++) if(diff&(1<<i)){ bool d=keyStable&(1<<i); if(d){ pressCount[i]++; logln("key " + String(i) + " down"); onKey(i); } drawKey(i,d); }
  }
}
void splash(){
  lcd.fillScreen(BG);
  for(int i=0;i<3;i++) lcd.drawRect(14+i*6,14+i*6,800-28-i*12,480-28-i*12, i==1?AMBER:DIM);
  lcd.drawBitmap((800-TITLE_W)/2,120,TITLE,TITLE_W,TITLE_H,AMBER);
  lcd.drawBitmap((800-SUB_W)/2,120+TITLE_H+30,SUB,SUB_W,SUB_H,0xFFFF);
}
String logbuf;
void logln(const String& s){ Serial.println(s); logbuf += String(millis()/1000) + "s " + s + "\n"; if(logbuf.length()>4000) logbuf.remove(0, logbuf.length()-4000); }
bool authed(){ if(http.header("X-Key")==OTA_KEY || http.arg("key")==OTA_KEY) return true; http.send(403,"text/plain","bad key\n"); return false; }

// ---- raw printer passthrough: POST /raw?key=..&pause_after=N&pause_ms=M  body = ESC/POS bytes
uint8_t* rawBuf=nullptr; size_t rawLen=0, rawCap=0; volatile bool printing=false;
size_t pauseAfter=0; uint32_t pauseMs=0; size_t rowBytes=0; uint32_t rowMs=0; bool framed=false;
void rawBody(){
  HTTPRaw& raw=http.raw();
  if(raw.status==RAW_START){
    if(printing){ rawLen=0; return; }
    if(!rawBuf){ rawCap=256*1024; rawBuf=(uint8_t*)ps_malloc(rawCap); }
    rawLen=0;
  } else if(raw.status==RAW_WRITE && rawBuf && !printing){
    size_t n=min(raw.currentSize, rawCap-rawLen); memcpy(rawBuf+rawLen, raw.buf, n); rawLen+=n;
  }
}
void printTask(void*){
  uint32_t t0=millis();
  if(framed){   // body = repeated [u32 len LE][u16 pause_ms LE][len bytes]: write chunk, flush, wait pause_ms
    size_t i=0; int n=0;
    while(i+6<=rawLen){
      uint32_t len=rawBuf[i]|(rawBuf[i+1]<<8)|(rawBuf[i+2]<<16)|((uint32_t)rawBuf[i+3]<<24); uint16_t pm=rawBuf[i+4]|(rawBuf[i+5]<<8); i+=6;
      if(i+len>rawLen) break;
      Serial1.write(rawBuf+i,len); Serial1.flush(); if(pm) delay(pm); i+=len; n++;
    }
    logln("raw: framed " + String(n) + " chunks in " + String(millis()-t0) + " ms");
    status(String("taro-pc.local  ") + WiFi.localIP().toString() + "  " FW_VERSION, GREEN);
    printing=false; vTaskDelete(nullptr); return;
  }
  size_t start=0;
  if(pauseAfter && pauseAfter<rawLen){ Serial1.write(rawBuf,pauseAfter); Serial1.flush(); delay(pauseMs); start=pauseAfter; }
  size_t step = rowBytes ? rowBytes : 64;
  for(size_t i=start;i<rawLen;i+=step){ Serial1.write(rawBuf+i, min(step, rawLen-i)); if(rowMs){ Serial1.flush(); delay(rowMs); } }
  Serial1.flush();
  logln("raw: printed " + String(rawLen) + " B in " + String(millis()-t0) + " ms");
  status(String("taro-pc.local  ") + WiFi.localIP().toString() + "  " FW_VERSION, GREEN);
  printing=false; vTaskDelete(nullptr);
}

// ---- microSD (SPI: SCK 12, MISO 13, MOSI 11, CS 10). Print jobs = framed files /jobs/*.job
bool sdOk=false; File upFile; String upPath;
void sdSetup(){
  SPI.begin(12,13,11,10);
  sdOk = SD.begin(10, SPI, 20000000);
  if(sdOk){ SD.mkdir("/jobs"); logln("SD ok, " + String((uint32_t)(SD.cardSize()/1048576)) + " MB"); } else logln("SD: not found");
}
void sdUpBody(){                       // PUT /sd?path=/jobs/x.job  body = file
  HTTPRaw& raw=http.raw();
  if(raw.status==RAW_START){ if(http.header("X-Key")!=OTA_KEY || !sdOk) return; upPath=http.header("X-Path"); SD.remove(upPath); upFile=SD.open(upPath, FILE_WRITE); }
  else if(raw.status==RAW_WRITE){ if(upFile) upFile.write(raw.buf, raw.currentSize); }
  else if(raw.status==RAW_END || raw.status==RAW_ABORTED){ if(upFile){ upFile.close(); logln("SD: wrote " + upPath + " " + String(raw.totalSize) + " B"); } }
}
String jobPath; 
void jobTask(void*){              // stream a framed job file: [u32 len][u16 pause][bytes]...
  uint32_t t0=millis(); File f=SD.open(jobPath); int n=0;
  static uint8_t* buf=nullptr; if(!buf) buf=(uint8_t*)ps_malloc(64*1024);
  while(f && f.available()>=6){
    uint8_t h[6]; f.read(h,6); uint32_t len=h[0]|(h[1]<<8)|(h[2]<<16)|((uint32_t)h[3]<<24); uint16_t pm=h[4]|(h[5]<<8);
    while(len){ size_t k=min((uint32_t)(64*1024),len); f.read(buf,k); Serial1.write(buf,k); len-=k; }
    Serial1.flush(); if(pm) delay(pm); n++;
  }
  if(f) f.close();
  logln("job " + jobPath + ": " + String(n) + " chunks in " + String(millis()-t0) + " ms");
  status(String("taro-pc.local  ") + WiFi.localIP().toString() + "  " FW_VERSION, GREEN);
  printing=false; vTaskDelete(nullptr);
}
bool startJob(const String& path){
  if(printing || !sdOk || !SD.exists(path)) { logln("job refused: " + path); return false; }
  printing=true; jobPath=path; status("printing " + path, AMBER);
  xTaskCreatePinnedToCore(jobTask,"job",6144,nullptr,1,nullptr,0); return true;
}
std::vector<String> listJobs(const char* prefix){
  std::vector<String> v; File d=SD.open("/jobs"); if(!d) return v;
  for(File f=d.openNextFile(); f; f=d.openNextFile()){ String n=f.name(); if(n.startsWith(prefix) && n.endsWith(".job")) v.push_back(String("/jobs/")+n); f.close(); }
  return v;
}
void onKey(int i){                // 0 = one card (random c_*.job), 1 = three cards (t_*), 2 = yes/no (y_*)
  const char* pre[3]={"c_","t_","y_"};
  auto v=listJobs(pre[i]); if(v.empty()) v=listJobs("c_");
  if(v.empty()){ status("no jobs on SD", 0xF800); return; }
  startJob(v[esp_random()%v.size()]);
}

void handleUpdateBody(){
  HTTPRaw& raw = http.raw();
  if(raw.status==RAW_START){
    if(http.header("X-Key")!=OTA_KEY){ logln("OTA: bad key"); return; }
    logln("OTA: start"); status("OTA update...", AMBER); if(!Update.begin(UPDATE_SIZE_UNKNOWN)) logln("OTA: begin failed");
  } else if(raw.status==RAW_WRITE){
    if(Update.isRunning() && Update.write(raw.buf, raw.currentSize)!=raw.currentSize) logln("OTA: write failed");
  } else if(raw.status==RAW_END){
    if(Update.isRunning()){ if(Update.end(true)) logln("OTA: ok, " + String(raw.totalSize) + " bytes"); else logln("OTA: end failed " + String(Update.errorString())); }
  }
}

void setup(){
  Serial.begin(115200);
  prefs.begin("taro"); printerBaud=prefs.getUInt("baud",PRINTER_BAUD_DEFAULT);
  Serial1.begin(printerBaud, SERIAL_8N1, -1, PRINTER_TX);
  delay(300); Serial1.write(27); Serial1.write('@');      // ESC @ clears junk from the TX start-up glitch (a newline would print it)
  logln("Taro-PC base " FW_VERSION); logln("printer baud " + String(printerBaud));
  lcd.init(); lcd.setBrightness(200); splash(); keysSetup(); sdSetup(); status("WiFi...");

  WiFi.setHostname("taro-pc");
  WiFiManager wm; wm.setConnectTimeout(15); wm.setConfigPortalTimeout(600);
  wm.setAPCallback([](WiFiManager*){ status("WiFi setup: join Taro-PC-setup", AMBER); });
  if(!wm.autoConnect("Taro-PC-setup")){ logln("WiFi: portal timeout, reboot"); ESP.restart(); }
  logln("WiFi: " + WiFi.SSID() + " ip " + WiFi.localIP().toString());
  MDNS.begin("taro-pc"); MDNS.addService("http","tcp",80);

  const char* hdrs[]={"X-Key","X-Pause-After","X-Pause-Ms","X-Row-Bytes","X-Row-Ms","X-Framed","X-Path"}; http.collectHeaders(hdrs,7);   // query args are not parsed for raw POST bodies
  http.on("/", [](){ http.send(200,"text/plain", String("Taro-PC base " FW_VERSION "\nip ") + WiFi.localIP().toString() +
      "\nrssi " + WiFi.RSSI() + "\nuptime " + millis()/1000 + "s\nheap " + ESP.getFreeHeap() + "\n"); });
  http.on("/log", [](){ http.send(200,"text/plain", logbuf); });
  http.on("/update", HTTP_POST, [](){
      if(!authed()) return;
      bool ok = !Update.hasError() && Update.isFinished();
      http.send(ok?200:500, "text/plain", ok ? "OK, rebooting\n" : String("FAIL ") + Update.errorString() + "\n");
      if(ok){ delay(300); ESP.restart(); } },
    handleUpdateBody);
  http.on("/raw", HTTP_POST, [](){
      if(!authed()) return;
      if(printing){ http.send(409,"text/plain","busy\n"); return; }
      pauseAfter=http.header("X-Pause-After").toInt(); pauseMs=http.header("X-Pause-Ms").toInt();
      framed=http.header("X-Framed")=="1"; rowBytes=http.header("X-Row-Bytes").toInt(); rowMs=http.header("X-Row-Ms").toInt();
      logln("raw: pause " + String(pauseMs) + " ms after " + String(pauseAfter) + " B, rows " + String(rowBytes) + " B +" + String(rowMs) + " ms");
      printing=true; status("printing " + String(rawLen) + " B...", AMBER);
      logln("raw: got " + String(rawLen) + " B");
      xTaskCreatePinnedToCore(printTask,"print",4096,nullptr,1,nullptr,0);
      http.send(200,"text/plain", String("queued ") + rawLen + " B\n"); },
    rawBody);
  http.on("/baud", [](){ if(!authed()) return; uint32_t b=http.arg("b").toInt();
      if(b){ printerBaud=b; prefs.putUInt("baud",b); Serial1.updateBaudRate(b); logln("printer baud -> "+String(b)); }
      http.send(200,"text/plain", String(printerBaud)+"\n"); });
  http.on("/keys", [](){ http.send(200,"text/plain", String("pcf ")+(pcfOk?"ok":"missing")+" state "+keyStable+" counts "+pressCount[0]+","+pressCount[1]+","+pressCount[2]+"\n"); });
  http.on("/sd", HTTP_PUT, [](){ if(!authed()) return; http.send(sdOk?200:500,"text/plain", sdOk?"ok\n":"no sd\n"); }, sdUpBody);
  http.on("/sd", HTTP_GET, [](){ String o; File d=SD.open("/jobs"); if(d) for(File f=d.openNextFile(); f; f=d.openNextFile()){ o+=String(f.name())+" "+f.size()+"\n"; f.close(); } http.send(200,"text/plain", sdOk? o : String("no sd\n")); });
  http.on("/job", [](){ if(!authed()) return; bool ok=startJob(http.arg("p")); http.send(ok?200:409,"text/plain", ok?"started\n":"refused\n"); });
  http.on("/busy", [](){ http.send(200,"text/plain", printing?"1\n":"0\n"); });
  http.onNotFound([](){ http.send(404,"text/plain","not found\n"); });
  http.on("/print", [](){ if(!authed()) return; String t=http.arg("t"); Serial1.print(t+"\n\n\n"); Serial1.flush(); logln("print: "+t); http.send(200,"text/plain","printed\n"); });
  http.on("/reboot", [](){ if(!authed()) return; http.send(200,"text/plain","rebooting\n"); delay(200); ESP.restart(); });
  http.begin();
  logln("HTTP ready: http://taro-pc.local/");
  status(String("taro-pc.local  ") + WiFi.localIP().toString() + "  " FW_VERSION, GREEN);
}
void loop(){ http.handleClient(); keysLoop(); }
