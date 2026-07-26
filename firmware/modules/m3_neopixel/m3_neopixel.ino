/**
 * M3. NeoPixel 12픽셀 LED 바 모듈 테스트 (양 보드 공통)
 * --------------------------------------------------------------
 * 대상: WS2812 NeoPixel 스트립 12픽셀 → Uno D7 (DIN)
 * 연결: DIN→D7, 5V→5V, GND→GND. (DIN에 330Ω 직렬, 5V-GND간 1000uF 권장)
 * 라이브러리: Adafruit_NeoPixel
 *
 * 검증 목표 (docs/06 M3):
 *   [1] 12픽셀 지정색 정확 표시
 *   [2] 프로젝트 색 매핑 — 평상/노랑(A)/보라(B)/초록(C)/빨강(경고)
 *   [3] 밝기 제한값에서 Uno 5V로 안정 구동 (전류/발열 확인)
 *
 * 주의: 풀밝기 흰색 12px ≈ 720mA → Uno 레귤레이터 초과 가능.
 *       BRIGHTNESS 로 제한. 흰색 풀밝기 테스트는 외부 5V 권장.
 */

#include <Adafruit_NeoPixel.h>

#define LED_PIN    7
#define LED_COUNT  12
#define BRIGHTNESS 60      // 0~255. 전류 제한(데모는 이 정도면 충분히 밝음)

Adafruit_NeoPixel strip(LED_COUNT, LED_PIN, NEO_GRB + NEO_KHZ800);

// 프로젝트 색 매핑 (docs/01,04) — 통합에서 그대로 사용
struct NamedColor { const char* name; uint8_t r, g, b; };
const NamedColor SCENES[] = {
  {"IDLE 평상(은은한 흰색)", 30, 30, 30},
  {"A 알림 = 노랑",          255, 200, 0},
  {"B 요청 = 보라",          150, 0, 200},
  {"C 감사 = 초록",          0, 220, 0},
  {"ALERT 경고 = 빨강",      255, 0, 0},
  {"OFF 소등",               0, 0, 0},
};
const uint8_t SCENE_COUNT = sizeof(SCENES) / sizeof(SCENES[0]);

void fillAll(uint8_t r, uint8_t g, uint8_t b) {
  for (uint16_t i = 0; i < LED_COUNT; i++) strip.setPixelColor(i, strip.Color(r, g, b));
  strip.show();
}

void setup() {
  Serial.begin(115200);
  delay(200);
  Serial.println(F("=== M3 NeoPixel test ==="));
  strip.begin();
  strip.setBrightness(BRIGHTNESS);
  strip.show();   // 전체 소등으로 시작
  Serial.print(F("LED_COUNT=")); Serial.print(LED_COUNT);
  Serial.print(F("  BRIGHTNESS=")); Serial.println(BRIGHTNESS);

  // 픽셀 주소 확인용: 한 픽셀씩 흰색으로 흘리기(1~12 순차 점등)
  Serial.println(F("픽셀 순차 점등(주소 확인)..."));
  fillAll(0, 0, 0);
  for (uint16_t i = 0; i < LED_COUNT; i++) {
    strip.setPixelColor(i, strip.Color(40, 40, 40));
    strip.show();
    delay(120);
  }
  delay(400);
  Serial.println(F("---"));
}

void loop() {
  for (uint8_t s = 0; s < SCENE_COUNT; s++) {
    Serial.print(F("[scene] "));
    Serial.println(SCENES[s].name);
    fillAll(SCENES[s].r, SCENES[s].g, SCENES[s].b);
    delay(1800);
  }
}
