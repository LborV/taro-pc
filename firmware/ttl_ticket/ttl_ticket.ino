// Taro-PC: print the USB-verified ticket over TTL (9600, IO38) with the same recipe:
// ESC @, heat ESC 7 7 140 40, ONE GS v 0 for the whole image, rows streamed (50 ms/row at 9600).
// p = print ticket, t = plain text check.
#include "ticket.h"
#define TX 38
void ticketPrint(){
  uint8_t init[]={27,'@'}; Serial1.write(init,2); delay(100);
  uint8_t heat[]={27,'7',7,140,40}; Serial1.write(heat,5); Serial1.flush(); delay(200);
  uint8_t hdr[]={29,'v','0',0,(uint8_t)T_WB,0,(uint8_t)(T_H&255),(uint8_t)(T_H>>8)}; Serial1.write(hdr,8);
  Serial1.flush(); delay(150);   // printer drops ~12 bytes right after a GS v header at 9600 -> whole image shifted left ~96 px
  uint32_t t0=millis();
  for(uint16_t r=0;r<T_H;r++) Serial1.write(TICKET+r*T_WB,T_WB);
  Serial1.flush();
  uint8_t feed[]={27,'d',4}; Serial1.write(feed,3);
  uint8_t reheat[]={27,'7',7,80,2}; Serial1.write(reheat,5); Serial1.flush();
  Serial.printf("ticket sent in %lu ms\n", millis()-t0);
}
// d = diagnostic strip: text pattern, 8-row bar, 120-row ticket slice with 0 / 20 ms extra per row
void slice(uint16_t from,uint16_t h,uint16_t extra){
  uint8_t hdr[]={29,'v','0',0,(uint8_t)T_WB,0,(uint8_t)(h&255),(uint8_t)(h>>8)}; Serial1.write(hdr,8);
  for(uint16_t r=0;r<h;r++){ Serial1.write(TICKET+(from+r)*T_WB,T_WB); if(extra){Serial1.flush(); delay(extra);} }
  Serial1.flush(); delay(300);
}
void diag(){
  uint8_t init[]={27,'@'}; Serial1.write(init,2); delay(100);
  uint8_t heat[]={27,'7',7,140,40}; Serial1.write(heat,5); delay(20);
  Serial1.print("1 0123456789ABCDEFGHIJKLMNOPQRSTUV\n1 abcdefghijklmnopqrstuvwxyz!?#$%&*\n"); Serial1.flush(); delay(300);
  Serial1.print("2 bar:\n"); Serial1.flush(); delay(100);
  uint8_t bh[]={29,'v','0',0,48,0,8,0}; Serial1.write(bh,8); for(int i=0;i<48*8;i++) Serial1.write(0xFF); Serial1.flush(); delay(300);
  Serial1.print("\n3 slice 0ms:\n"); Serial1.flush(); delay(100); slice(160,120,0);
  Serial1.print("\n4 slice +20ms:\n"); Serial1.flush(); delay(100); slice(160,120,20);
  Serial1.print("\nend\n\n\n");
  uint8_t reheat[]={27,'7',7,80,2}; Serial1.write(reheat,5); Serial1.flush(); Serial.println("diag sent");
}
// f = frame test: 64-row box (border + "L" block left, "R" block right), after heat cmd wait 20 ms vs 500 ms
void frame(uint16_t wait){
  uint8_t init[]={27,'@'}; Serial1.write(init,2); delay(300);
  Serial1.printf("wait %u:\n",wait); Serial1.flush(); delay(200);
  uint8_t heat[]={27,'7',7,140,40}; Serial1.write(heat,5); Serial1.flush(); delay(wait);
  uint8_t hdr[]={29,'v','0',0,48,0,64,0}; Serial1.write(hdr,8);
  for(int r=0;r<64;r++) for(int b=0;b<48;b++){
    uint8_t v=0;
    if(r<2||r>61) v=0xFF;                       // top/bottom border
    if(b==0) v|=0x80; if(b==47) v|=0x01;        // left/right border
    if(r>16&&r<48&&(b==2||b==3)) v=0xFF;        // left block
    if(r>16&&r<48&&b==44) v=0xF0;               // narrow right block
    Serial1.write(v);
  }
  Serial1.flush(); delay(300); Serial1.print("\n");
}
void frames(){ frame(20); frame(500); Serial1.print("\n\n"); uint8_t reheat[]={27,'7',7,80,2}; Serial1.write(reheat,5); Serial1.flush(); Serial.println("frames sent"); }
void setup(){Serial.begin(115200); Serial1.setTxBufferSize(1024); Serial1.begin(9600,SERIAL_8N1,-1,TX); delay(1500); Serial.println("ready p/t");}
void loop(){ if(Serial.available()){char c=Serial.read();
  if(c=='p') ticketPrint();
  if(c=='d') diag();
  if(c=='f') frames();
  if(c=='t'){ Serial1.print("TTL text ok\n\n\n"); Serial1.flush(); Serial.println("text sent"); } } }
