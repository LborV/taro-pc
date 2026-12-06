// Taro-PC: compact ticket over TTL @9600. Only inked rows/bytes are sent; blank rows -> ESC J n,
// side crop -> GS L (left margin, dots). p = print.
#include "ticket2.h"
#define TX 38
void w(std::initializer_list<uint8_t> l){ for(auto c:l) Serial1.write(c); }
void ticketPrint(){
  uint32_t t0=millis();
  Serial1.write('\n'); w({27,'@'}); Serial1.flush(); delay(200);
  w({27,'7',7,140,40}); Serial1.flush(); delay(200);
  for(uint16_t i=0;i<NSEG;i++){
    const Seg&s=SEGS[i];
    if(s.feed){ w({27,'J',s.feed}); }
    uint16_t m=s.x*8; w({29,'L',(uint8_t)(m&255),(uint8_t)(m>>8)});
    w({29,'v','0',0,s.wb,0,(uint8_t)(s.h&255),(uint8_t)(s.h>>8)});
    Serial1.flush(); delay(150);                       // printer loses bytes right after the header
    Serial1.write(BLOB+s.off,(size_t)s.wb*s.h); Serial1.flush();
  }
  w({29,'L',0,0}); w({27,'d',4}); w({27,'7',7,80,2}); Serial1.flush();
  Serial.printf("ticket2 sent in %lu ms\n", millis()-t0);
}
void setup(){Serial.begin(115200); Serial1.setTxBufferSize(1024); Serial1.begin(9600,SERIAL_8N1,-1,TX); delay(1500); Serial.println("ready p");}
void loop(){ if(Serial.available()&&Serial.read()=='p') ticketPrint(); }
