// Which bytes survive the TTL link? Each test is a tiny 8-row bitmap, labelled.
// A: DC2 * (header has no 0x00), data 0x7E (no 0x00, no high bit)
// B: DC2 *, data 0xFF (high bit)
// C: GS v 0 (header has 0x00), data 0x7E
// D: DC2 *, data 0x00/0x7E alternating rows (zeros in data)
#define TX 38
void lbl(const char*s){ Serial1.print(s); Serial1.flush(); delay(150); }
void dc2(uint8_t fill, bool zebra){ uint8_t h[]={18,42,8,48}; Serial1.write(h,4);
  for(int r=0;r<8;r++) for(int i=0;i<48;i++) Serial1.write(zebra&&(r&1)?0x00:fill); Serial1.flush(); delay(300); }
void run(){
  uint8_t init[]={27,'@'}; Serial1.write(init,2); delay(100);
  lbl("A:\n"); dc2(0x7E,false);
  lbl("\nB:\n"); dc2(0xFF,false);
  lbl("\nC:\n"); { uint8_t h[]={29,'v','0',0,48,0,8,0}; Serial1.write(h,8); for(int i=0;i<384;i++) Serial1.write(0x7E); Serial1.flush(); delay(300); }
  lbl("\nD:\n"); dc2(0x7E,true);
  lbl("\nend\n\n\n"); Serial.println("bytes test sent");
}
void setup(){Serial.begin(115200); Serial1.begin(19200,SERIAL_8N1,-1,TX); delay(1500); Serial.println("ready x");}
void loop(){ if(Serial.available()&&Serial.read()=='x') run(); }
