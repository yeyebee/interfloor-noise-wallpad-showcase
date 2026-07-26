/* 폰트 크기 자(ruler) — fontSize 0~4 실제 렌더 크기 확인용. 위층(COM11) 임시 업로드. */
#include "DFRobot_LcdDisplay.h"
#include <Wire.h>
DFRobot_Lcd_IIC lcd(&Wire, 0x2C);

void setup(){
  Wire.begin();
  lcd.begin();
  lcd.setBackgroundColor(0xFFFFFF);
  lcd.cleanScreen();
  delay(300);
  // 각 줄: "fN 가나다힘123" 을 fontSize N 으로
  lcd.drawString(6,  6, "f0 가나다123", 0, 0x000000);
  lcd.drawString(6, 56, "f1 가나다123", 1, 0xE03131);
  lcd.drawString(6,106, "f2 가나다123", 2, 0x1C7ED6);
  lcd.drawString(6,156, "f3 가나다123", 3, 0x2F9E44);
  lcd.drawString(6,206, "f4 가나다123", 4, 0x7048E8);
}
void loop(){}
