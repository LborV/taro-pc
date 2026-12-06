// Is Serial1's real baud what we ask for? Route UART1 TX to IO43 (CH340 -> laptop) and print at begin(9600).
void setup(){ delay(1500); Serial.end(); Serial1.begin(9600,SERIAL_8N1,-1,43); }
void loop(){ Serial1.print("UART1 begin(9600) says hello 0123456789\r\n"); delay(300); }
