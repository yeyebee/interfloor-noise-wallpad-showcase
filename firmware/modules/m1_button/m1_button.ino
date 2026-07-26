/**
 * M1. 버튼 3개 모듈 테스트 (양 보드 공통)
 * --------------------------------------------------------------
 * 대상: VCC/GND/OUT 3핀 버튼 모듈 ×3 (저항 내장 추정)
 * 연결: OUT → Uno D4(A), D5(B), D6(C). 모듈 VCC=5V, GND 공통.
 *
 * 검증 목표 (docs/06 M1):
 *   [1] OUT 로직레벨 확정 — 평상(idle) vs 누름(pressed) 레벨 관측
 *       → active-high(누르면 HIGH) 인지 active-low(누르면 LOW) 인지 판별
 *   [2] 핀모드 확정 — 모듈이 VCC/GND로 능동 구동하므로 INPUT 으로 시작.
 *       (만약 라인이 떠서 불안정하면 INPUT_PULLUP 재시도 — 아래 USE_PULLUP)
 *   [3] 디바운스(30ms) 후 안정적 엣지 검출, 채터 없음
 *
 * 사용법: 업로드 후 시리얼모니터 115200. 각 버튼을 천천히/빠르게 눌러본다.
 *   - "raw" 스냅샷으로 idle 레벨 확인 (안 누른 상태에서 0인지 1인지)
 *   - 누를 때 "BTN x: <- ... PRESS/RELEASE" 로그로 활성레벨/디바운스 확인
 *
 * === M1 결과(실측 확정) ===
 *   버튼 active-low: idle HIGH(1), 누름 LOW(0). 모듈 온보드 풀업 보유.
 *   핀모드 INPUT_PULLUP 채택(견고). 디바운스 30ms 채터 없음.
 *   D4=A, D5=B, D6=C 정상. → firmware/common/board_config.h 에 반영.
 */

// 버튼 핀 (docs/02 핀맵)
const uint8_t BTN_PIN[3] = {4, 5, 6};
const char    BTN_NAME[3] = {'A', 'B', 'C'};

// [확정] active-low 버튼 → INPUT_PULLUP. (진단 시엔 false 로 바꿔 idle 레벨 관측)
const bool USE_PULLUP = true;

const unsigned long DEBOUNCE_MS = 30;
const unsigned long SNAPSHOT_MS = 2000;   // idle 레벨 주기 출력

int           lastRaw[3];          // 마지막 raw 읽기
int           stableState[3];      // 디바운스된 안정 상태
unsigned long lastChangeMs[3];     // 마지막 raw 변화 시각
unsigned long lastSnapshot = 0;

void setup() {
  Serial.begin(115200);
  delay(200);
  Serial.println(F("=== M1 Button test ==="));
  Serial.print(F("pinMode: "));
  Serial.println(USE_PULLUP ? F("INPUT_PULLUP") : F("INPUT"));

  for (uint8_t i = 0; i < 3; i++) {
    pinMode(BTN_PIN[i], USE_PULLUP ? INPUT_PULLUP : INPUT);
    int r = digitalRead(BTN_PIN[i]);
    lastRaw[i] = r;
    stableState[i] = r;
    lastChangeMs[i] = 0;
  }
  Serial.println(F("초기 idle 레벨 (안 누른 상태):"));
  printSnapshot();
  Serial.println(F("이제 A/B/C 를 눌러보세요. PRESS/RELEASE 로그를 관찰합니다."));
  Serial.println(F("---"));
}

void printSnapshot() {
  Serial.print(F("raw  A="));
  Serial.print(digitalRead(BTN_PIN[0]));
  Serial.print(F("  B="));
  Serial.print(digitalRead(BTN_PIN[1]));
  Serial.print(F("  C="));
  Serial.println(digitalRead(BTN_PIN[2]));
}

void loop() {
  unsigned long now = millis();

  for (uint8_t i = 0; i < 3; i++) {
    int r = digitalRead(BTN_PIN[i]);
    if (r != lastRaw[i]) {           // raw 변화 → 디바운스 타이머 리셋
      lastRaw[i] = r;
      lastChangeMs[i] = now;
    }
    // 마지막 변화 후 DEBOUNCE_MS 동안 유지되면 안정 상태로 확정
    if ((now - lastChangeMs[i]) >= DEBOUNCE_MS && r != stableState[i]) {
      stableState[i] = r;
      Serial.print(F("BTN "));
      Serial.print(BTN_NAME[i]);
      Serial.print(F(": level="));
      Serial.print(r);
      // active-high/low 단정은 idle 레벨과 비교해 사용자가 판단.
      // 여기선 "변화 방향"만 표시.
      Serial.print(F("  ("));
      Serial.print(r == HIGH ? F("HIGH") : F("LOW"));
      Serial.print(F(")  t="));
      Serial.println(now);
    }
  }

  if (now - lastSnapshot >= SNAPSHOT_MS) {
    lastSnapshot = now;
    printSnapshot();
  }
}
