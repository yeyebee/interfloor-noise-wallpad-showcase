/**
 * M2. DFR0997 LCD 모듈 테스트
 * --------------------------------------------------------------
 * 대상: DFRobot Gravity 2.0" IPS Color Serial Display (DFR0997, ESP32-S3 온보드)
 * 연결: I2C — Uno A4(SDA)/A5(SCL), 기본 주소 0x2C. VCC=5V, GND 공통.
 * 라이브러리: DFRobot_LcdDisplay (Arduino Library Manager에서 설치)
 *   https://github.com/DFRobot/DFRobot_LcdDisplay
 *
 * 검증 목표 (docs/06-모듈테스트계획.md M2):
 *   [1] I2C 통신/주소 OK, begin 성공
 *   [2] *** 한글 렌더링 *** — 버튼 A/B/C 메시지 한글이 안 깨지고 표시되는가
 *   [3] "소음 지수" 가로 게이지바 (setBarValue 0~100) 동작
 *   [4] GAUGE → ALERT 전환 연출(배경/색 경고 스타일) — docs/04 LCD 상태머신 예행연습
 *
 * 참고: 라이브러리 font 예제가 "안녕하세요"를 직접 출력 → 한글 공식 지원 확인됨.
 *       이 스케치는 실제 프로젝트 문구로 그게 사실인지 눈으로 확정하는 단계.
 *
 * 주의: .ino 는 UTF-8 로 저장되어야 한글이 올바로 전송됨 (이 파일 UTF-8).
 */

#include "DFRobot_LcdDisplay.h"

// I2C 모드. 기본 주소 0x2C.
DFRobot_Lcd_IIC lcd(&Wire, /*I2CAddr*/ 0x2C);

// --- 프로젝트 실제 문구 (docs/01) ---
const char* MSG_A = "조금만 조심해 주세요";       // 버튼 A (알림) / 노랑
const char* MSG_B = "잠시만 함께 배려해 주세요";   // 버튼 B (요청) / 보라
const char* MSG_C = "배려해 주셔서 감사합니다";    // 버튼 C (감사) / 초록
const char* GAUGE_TITLE = "소음 지수";
const char* ALERT_TEXT  = "소음 경고!";

// --- 게이지바 레이아웃 (320x240 화면 기준) ---
const int BAR_X = 20, BAR_Y = 140, BAR_W = 280, BAR_H = 28;

uint8_t barId = 0;

void scene(const char* tag) {
  Serial.print(F("[scene] "));
  Serial.println(tag);
}

// 화면 깨끗이 + 배경색 지정
void clearTo(uint32_t bg) {
  lcd.setBackgroundColor(bg);
  lcd.cleanScreen();
  delay(300);
}

void setup() {
  Serial.begin(115200);
  delay(200);
  Serial.println(F("=== M2 DFR0997 LCD test ==="));

  lcd.begin();
  lcd.cleanScreen();
  delay(500);
  Serial.println(F("lcd.begin() done. (응답 없으면 배선/주소 0x2C 확인)"));
}

void loop() {
  // -----------------------------------------------------------------
  // [2] 한글 렌더링 — 3개 버튼 메시지 한 화면에
  // -----------------------------------------------------------------
  scene("Korean font: A/B/C messages");
  clearTo(WHITE);
  lcd.drawString(10,  10, "한글 표시 테스트", 0, BLACK);
  lcd.drawString(10,  60, MSG_A, 0, ORANGE);   // 노랑 계열은 흰배경서 잘 안보여 ORANGE로 표시
  lcd.drawString(10, 100, MSG_B, 0, PURPLE);
  lcd.drawString(10, 140, MSG_C, 0, GREEN);
  lcd.drawString(10, 190, "위 4줄이 안깨지면 한글 OK", 1, DARKGREY);
  delay(4000);

  // -----------------------------------------------------------------
  // [3] GAUGE 상태 — "소음 지수" 게이지바 0 -> 100 애니메이션
  // -----------------------------------------------------------------
  scene("GAUGE: noise 0 -> 100");
  clearTo(WHITE);
  lcd.drawString(BAR_X, BAR_Y - 40, GAUGE_TITLE, 0, BLACK);
  // 가로 막대(width>height -> 가로). 색은 평상 초록.
  barId = lcd.creatBar(BAR_X, BAR_Y, BAR_W, BAR_H, GREEN);

  const int THRESHOLD_A = 70;   // docs/04 임계치 A (자기경고) — 테스트용 시각화
  bool inAlert = false;

  for (int noise = 0; noise <= 100; noise += 4) {
    lcd.setBarValue(barId, noise);

    // [4] GAUGE -> ALERT 전환: noise > 임계치 A 면 경고 연출
    if (noise > THRESHOLD_A && !inAlert) {
      inAlert = true;
      clearTo(RED);                                   // 경고 배경
      lcd.drawString(BAR_X, BAR_Y - 40, ALERT_TEXT, 0, WHITE);
      barId = lcd.creatBar(BAR_X, BAR_Y, BAR_W, BAR_H, YELLOW);
      lcd.setBarValue(barId, noise);
    }
    Serial.print(F("noise=")); Serial.println(noise);
    delay(120);
  }
  delay(1500);

  // -----------------------------------------------------------------
  // [4b] ALERT 해제 -> 평상 복귀 (히스테리시스 시연은 통합에서)
  // -----------------------------------------------------------------
  scene("recover to GAUGE idle");
  clearTo(WHITE);
  lcd.drawString(BAR_X, BAR_Y - 40, GAUGE_TITLE, 0, BLACK);
  barId = lcd.creatBar(BAR_X, BAR_Y, BAR_W, BAR_H, GREEN);
  lcd.setBarValue(barId, 15);
  lcd.drawString(10, 10, "M2 test loop 끝 — 3초후 반복", 1, DARKGREY);
  delay(3000);
}
