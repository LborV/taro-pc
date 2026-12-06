// Plain-text baud sweep on IO38: one labelled line per baud.
#define TX 38
const uint32_t B[]={9600,19200,38400,57600,115200};
void run(){ for(uint32_t b:B){ Serial1.end(); Serial1.begin(b,SERIAL_8N1,-1,TX); delay(200);
  Serial1.printf("BAUD %lu Hello Yana 0123456789\n",(unsigned long)b); Serial1.flush(); delay(800);}
  Serial1.end(); Serial1.begin(19200,SERIAL_8N1,-1,TX); Serial1.print("\n\n\n"); Serial1.flush(); Serial.println("sweep sent"); }
void setup(){Serial.begin(115200); Serial1.begin(19200,SERIAL_8N1,-1,TX); delay(1500); Serial.println("ready s");}
void loop(){ if(Serial.available()&&Serial.read()=='s') run(); }
