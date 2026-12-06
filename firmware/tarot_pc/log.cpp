#include "app.h"

static String buf;
void logln(const String& s) {
  Serial.println(s);
  buf += String(millis() / 1000) + "s " + s + "\n";
  if (buf.length() > 6000) buf.remove(0, buf.length() - 6000);
}
String logText() { return buf; }
