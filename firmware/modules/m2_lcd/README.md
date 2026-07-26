# M2 — DFR0997 LCD 모듈 테스트

## 준비
1. Arduino IDE → 라이브러리 매니저에서 **DFRobot_LcdDisplay** 설치.
   (또는 https://github.com/DFRobot/DFRobot_LcdDisplay 직접 추가)
2. 보드: **Arduino Uno**.

## 배선 (I2C)
| DFR0997 | Uno |
|---------|-----|
| VCC | 5V |
| GND | GND |
| SDA | A4 |
| SCL | A5 |

- 기본 I2C 주소 **0x2C**. (응답 없으면 I2C 스캐너로 주소 확인 후 스케치 수정)

## 실행
- `m2_lcd.ino` 업로드 (반드시 UTF-8 인코딩 유지 — 한글 깨짐 방지).
- 시리얼 모니터 **115200**.

## 합격 기준 (docs/06 M2 게이트)
- [ ] `lcd.begin()` 후 화면 점등 (I2C OK)
- [ ] **한글 4줄이 안 깨지고 표시** (가장 중요 — DFR0997 한글 실물 확정)
- [ ] "소음 지수" 가로 게이지바가 0→100 채워짐 (`setBarValue`)
- [ ] noise>70 에서 배경 빨강 경고 연출로 전환 (GAUGE→ALERT 예행연습)

## 메모
- 라이브러리 `font` 예제가 `"안녕하세요"`를 직접 출력 → **한글 공식 지원 확인됨**.
  이 테스트는 *프로젝트 실제 문구*로 눈으로 최종 확정하는 단계.
- 노랑(YELLOW)은 흰 배경에서 잘 안 보여 한글 테스트 화면에선 ORANGE로 표시.
  실제 LED 색(노랑)과는 무관 — LED는 M3에서 별도 검증.
- 확정된 API (통합에서 재사용):
  - `DFRobot_Lcd_IIC lcd(&Wire, 0x2C);` / `lcd.begin()` / `lcd.cleanScreen()`
  - `setBackgroundColor(0xRRGGBB)`
  - `drawString(x, y, "utf8문자열", fontSize/*0=24px,1=12px*/, color) -> labelId`
  - `updateString(id, x, y, str, fontSize, color)`
  - `creatBar(x, y, w, h, color) -> id` / `setBarValue(id, 0~100)` / `updateBar(...)`
  - `creatGauge(...)`, `drawLine(...)`, `drawRect(...)` 도 사용 가능
