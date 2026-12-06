// Taro-PC: printer smoke test. CrowPanel 5" GPIO_D (IO38, yellow wire) -> printer RXD, black -> printer GND.
// Prints a test line at 9600, then at 19200 baud. Verified 2026-12-06: this CSN-A2 runs at 19200 (9600 = garbage).
#define PRINTER_TX 38
const uint32_t BAUDS[] = {9600, 19200};

void printAt(uint32_t baud) {
  Serial1.end();
  Serial1.begin(baud, SERIAL_8N1, -1, PRINTER_TX);  // RX unused, TX = IO38
  delay(200);
  Serial1.write(0x1B); Serial1.write('@');          // ESC @ : reset printer
  delay(50);
  Serial1.printf("Taro-PC test @ %lu baud\n", (unsigned long)baud);
  Serial1.println("Hello, Yana!");
  Serial1.write("\n\n\n");
  Serial1.flush();
  Serial.printf("sent at %lu\n", (unsigned long)baud);
}

void setup() {
  Serial.begin(115200);
  delay(1500);
  for (uint32_t b : BAUDS) { printAt(b); delay(3000); }
  Serial.println("done; send 9 or 1 over USB serial to repeat at 9600/19200");
}

void loop() {
  if (Serial.available()) {
    char c = Serial.read();
    if (c == '9') printAt(9600);
    if (c == '1') printAt(19200);
  }
}
