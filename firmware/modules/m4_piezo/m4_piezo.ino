/**
 * M4. 피에조 진동센서 모듈 테스트 (위층 전용)
 * --------------------------------------------------------------
 * 대상: 피에조 압전소자 → Uno A0 (analog)
 * 목적 (docs/06 M4):
 *   [1] ADC raw 분포/베이스라인 측정
 *   [2] 충격 크기 → noise(0~100) 정규화 매핑
 *   [3] 임계치 A(자기 빨강경고) / B(무고방지 인정) 후보값 도출
 *
 * 측정 원리:
 *   - 시작 시 정적 상태 200샘플 평균으로 baseline 자동보정.
 *   - 매 루프 dev = |raw - baseline|. (피에조 양/음 스파이크 모두 포착)
 *   - PRINT_MS 창마다 그 창의 peak(dev 최대)를 출력 → 톡톡/세게침 크기 비교.
 *   - noise = min(100, peak * 100 / FULLSCALE). FULLSCALE 는 실측 후 튜닝.
 *
 * 사용법: 업로드 → 시리얼 115200.
 *   1) 가만히 둔 채 baseline/정적 peak(노이즈 플로어) 확인.
 *   2) 책상 가볍게 톡  → peak 기록.
 *   3) 세게 쿵         → peak 기록.
 *   → 정적 < B(가벼움) < A(세게) 가 되도록 임계치 후보 결정.
 *
 * 주의(H6): 피에조 충격 스파이크 보호 위해 A0-GND 1MΩ + 클램프 권장.
 */

#include "Arduino.h"

const uint8_t PIEZO_PIN = A0;
const unsigned long PRINT_MS = 150;      // 창 길이(출력 주기)
// [M4 실측 확정] idle 0~2, 톡 25~35, 강타 400~1020(포화).
// FULLSCALE=500 -> peak 500이면 게이지 100%. (board_config.h NOISE_FULLSCALE 와 일치)
int FULLSCALE = 500;

long baseline = 0;
int  windowPeak = 0;
int  sessionPeak = 0;
unsigned long lastPrint = 0;

void calibrateBaseline() {
  long sum = 0;
  const int N = 200;
  for (int i = 0; i < N; i++) { sum += analogRead(PIEZO_PIN); delay(1); }
  baseline = sum / N;
}

void printBar(int noise) {
  // 0~100 -> 20칸 텍스트 게이지
  int n = noise / 5;
  Serial.print('[');
  for (int i = 0; i < 20; i++) Serial.print(i < n ? '#' : '.');
  Serial.print(']');
}

void setup() {
  Serial.begin(115200);
  delay(200);
  Serial.println(F("=== M4 Piezo test ==="));
  Serial.println(F("정적 보정중... 건드리지 마세요"));
  calibrateBaseline();
  Serial.print(F("baseline(ADC) = "));
  Serial.println(baseline);
  Serial.print(F("FULLSCALE(dev->100) = "));
  Serial.println(FULLSCALE);
  Serial.println(F("이제: (1)정적 유지 (2)가볍게 톡 (3)세게 쿵 순서로 시험"));
  Serial.println(F("형식: peak=<창최대편차> noise=<0~100> [bar]  sessionPeak=<누적최대>"));
  Serial.println(F("---"));
  lastPrint = millis();
}

void loop() {
  int raw = analogRead(PIEZO_PIN);
  int dev = raw - (int)baseline;
  if (dev < 0) dev = -dev;
  if (dev > windowPeak) windowPeak = dev;
  if (dev > sessionPeak) sessionPeak = dev;

  unsigned long now = millis();
  if (now - lastPrint >= PRINT_MS) {
    lastPrint = now;
    long noise = (long)windowPeak * 100 / FULLSCALE;
    if (noise > 100) noise = 100;

    Serial.print(F("peak="));
    Serial.print(windowPeak);
    Serial.print(F("\tnoise="));
    Serial.print(noise);
    Serial.print(' ');
    printBar(noise);
    Serial.print(F("  sessionPeak="));
    Serial.println(sessionPeak);

    windowPeak = 0;   // 창 리셋
  }
}
