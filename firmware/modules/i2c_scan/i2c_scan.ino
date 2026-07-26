/* I2C 스캐너 — 연결된 I2C 장치 주소 탐색 (LCD 진단용) */
#include <Wire.h>
void setup(){
  Serial.begin(115200);
  Wire.begin();
  delay(300);
  Serial.println(F("=== I2C scan ==="));
}
void loop(){
  uint8_t found=0;
  for(uint8_t a=1;a<127;a++){
    Wire.beginTransmission(a);
    if(Wire.endTransmission()==0){
      Serial.print(F("found 0x"));
      if(a<16)Serial.print('0');
      Serial.println(a,HEX);
      found++;
    }
  }
  if(!found) Serial.println(F("(없음 — 배선/전원 확인)"));
  Serial.println(F("---"));
  delay(2000);
}
