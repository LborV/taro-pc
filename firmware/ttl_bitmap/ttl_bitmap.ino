// Taro-PC: reproduce the USB-verified bitmap test over TTL (19200, IO38) to find what breaks.
// f = fast (whole image in one burst), s = slow (per-row pacing 30 ms), t = plain text check.
#include "small.h"
#define TX 38
void hdr(){ uint8_t h[]={29,'v','0',0,SW,0,SH,0}; Serial1.write(h,8); }
void run(char m){
  Serial1.write(27); Serial1.write('@'); delay(100);
  Serial1.printf("TTL %c:\n", m); Serial1.flush(); delay(200);
  if(m=='t'){ Serial1.print("plain text ok\n\n\n"); }
  else {
    hdr();
    for(uint8_t r=0;r<SH;r++){ Serial1.write(SMALL+r*SW,SW); if(m=='s'){Serial1.flush(); delay(30);} }
    Serial1.flush(); delay(300); Serial1.print("end\n\n\n");
  }
  Serial1.flush(); Serial.printf("sent %c\n",m);
}
void setup(){Serial.begin(115200); Serial1.begin(19200,SERIAL_8N1,-1,TX); delay(1500); Serial.println("ready f/s/t");}
void loop(){ if(Serial.available()){char c=Serial.read(); if(c=='f'||c=='s'||c=='t') run(c);} }
