// Taro-PC: print a pre-rendered Cyrillic bitmap on CSN-A2 (19200, IO38) via GS v 0, in 24-row bands.
#include "bitmap.h"
#define TX 38
// mode 'd': DC2 * r n (Adafruit-Thermal style, known to work on CSN-A2)
// mode 'g': GS v 0 with third byte 0x00 (as the CSN-A2 manual's decimal form says)
void printBitmap(char mode){
  Serial1.write(27); Serial1.write('@'); delay(50);
  Serial1.write(28); Serial1.write('.');            // make sure Kanji mode is off
  Serial1.printf("mode %c\n", mode); Serial1.flush(); delay(100);
  const uint16_t band = mode=='d' ? 255 : 24;
  for(uint16_t y=0;y<BMP_H;y+=band){
    uint16_t h=min<uint16_t>(band,BMP_H-y);
    if(mode=='d'){ uint8_t hdr[]={18,42,(uint8_t)h,(uint8_t)BMP_W_BYTES}; Serial1.write(hdr,4); }
    else         { uint8_t hdr[]={29,'v',0,0,(uint8_t)BMP_W_BYTES,0,(uint8_t)h,0}; Serial1.write(hdr,8); }
    for(uint16_t r=0;r<h;r++){ Serial1.write(BMP+(y+r)*BMP_W_BYTES,BMP_W_BYTES); Serial1.flush(); delayMicroseconds(800); }
    delay(50);
  }
  Serial1.print("\n\n\n"); Serial1.flush(); Serial.printf("bitmap sent mode %c\n", mode);
}
void setup(){Serial.begin(115200); Serial1.begin(19200,SERIAL_8N1,-1,TX); delay(1500); Serial.println("ready: d=DC2*, g=GS v 0x00");}
void loop(){ if(Serial.available()){char c=Serial.read(); if(c=='d'||c=='g') printBitmap(c);} }
