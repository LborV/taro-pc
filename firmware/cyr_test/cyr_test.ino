// Taro-PC: Cyrillic probe for CSN-A2 @19200 on IO38.
#define TX 38
const uint8_t CP866[]={143,224,168,162,165,226,44,32,159,173,160,33,32,241,240}; const uint8_t CP1251[]={207,240,232,226,229,242,44,32,223,237,224,33,32,184,168};
const uint8_t GB[]={167,177,167,226,167,218,167,211,167,214,167,228,44,32,167,193,167,223,167,209,33,32,167,215,167,167}; const uint8_t U8[]={208,159,209,128,208,184,208,178,208,181,209,130,44,32,208,175,208,189,208,176,33,32,209,145,208,129};
void w(const uint8_t*b,size_t n){Serial1.write(b,n);}
void cmd(std::initializer_list<uint8_t> l){for(auto c:l)Serial1.write(c);}
void codepages(){
  const uint8_t pages[]={6,7,17,18,46,59,73};
  cmd({27,'@'}); delay(50); cmd({28,'.'});  // cancel kanji
  for(uint8_t p:pages){
    cmd({27,'t',p});
    Serial1.printf("t%u 866:",p); w(CP866,sizeof CP866);
    Serial1.print(" 1251:"); w(CP1251,sizeof CP1251); Serial1.print("\n");
    Serial1.flush(); delay(400);
  }
  cmd({27,'t',0}); Serial1.print("\n\n"); Serial1.flush(); Serial.println("codepages sent");
}
void kanji(){
  cmd({27,'@'}); delay(50);
  for(uint8_t m=0;m<4;m++){
    cmd({27,'9',m}); cmd({28,'&'});
    Serial1.printf("9_%u GB:",m); w(GB,sizeof GB); Serial1.print("\n"); Serial1.flush(); delay(400);
    Serial1.printf("9_%u U8:",m); w(U8,sizeof U8); Serial1.print("\n"); Serial1.flush(); delay(400);
  }
  cmd({28,'.'}); Serial1.print("\n\n"); Serial1.flush(); Serial.println("kanji sent");
}
void setup(){Serial.begin(115200); Serial1.begin(19200,SERIAL_8N1,-1,TX); delay(1500); Serial.println("ready: c=codepages k=kanji");}
void loop(){ if(Serial.available()){char c=Serial.read(); if(c=='c')codepages(); if(c=='k')kanji();} }
