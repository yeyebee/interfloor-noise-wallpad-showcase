/**
 * board_config.h — 층간소음 월패드 공통 하드웨어 설정
 * 모듈 테스트(M1~)에서 실측 확정된 값만 모음. 통합 스케치(lower/upper)가 include.
 *
 * 확정 이력:
 *   M1 (버튼)  : active-low, INPUT_PULLUP, D4/D5/D6 = A/B/C
 *   M2 (LCD)   : DFR0997 I2C 0x2C, 한글 OK, drawString/creatBar/setBarValue
 */
#ifndef LAYER_NOISE_BOARD_CONFIG_H
#define LAYER_NOISE_BOARD_CONFIG_H

// ---------------- 버튼 (양 보드 공통) ----------------
// 실측: active-low (idle HIGH, 눌림 LOW). 모듈 온보드 풀업.
#define BTN_A_PIN        4
#define BTN_B_PIN        5
#define BTN_C_PIN        6
#define BTN_PINMODE      INPUT_PULLUP   // active-low 버튼 표준
#define BTN_PRESSED      LOW            // 눌렸을 때 레벨
#define BTN_DEBOUNCE_MS  30

// ---------------- LCD (DFR0997, 양 보드 공통) ----------------
// I2C: Uno A4(SDA)/A5(SCL). 기본 주소 0x2C.
#define LCD_I2C_ADDR     0x2C
// DFRobot_Lcd_IIC lcd(&Wire, LCD_I2C_ADDR); 로 사용.
// 한글: drawString(x,y,"UTF-8",fontSize,color). fontSize 0=24px,1=12px.

// ---------------- NeoPixel LED 바 (양 보드 공통) ----------------
#define LED_PIN          7
#define LED_COUNT        18

// ---------------- 위층 전용 ----------------
#define PIEZO_PIN        A0     // 진동 감지 (analog)
#define VIBE_PIN         8
#define BUZZER_PIN       9

// 피에조 진동 판정 (M4 실측 기준, 원시 peak=|raw-baseline| 단위)
//   실측: idle 0~2, 가벼운 톡 25~35, 강타 400~1020(ADC포화).
#define PIEZO_BASELINE_SAMPLES 200      // 시작 시 정적 평균(자동보정)
#define NOISE_FULLSCALE        400      // peak -> 0~100 게이지 환산. A(400)와 정렬 = 100%일 때 경고
#define THRESH_A_PEAK          400      // 임계치 A: 자기 빨강경고 (게이지 ~80%)
#define THRESH_B_PEAK          100      // 임계치 B: 무고방지 인정 (게이지 ~20%)
#define NOISE_WINDOW_B_MS      15000UL  // B 초과 정황 유효시간(무고방지 슬라이딩창)
#define NOISE_HYST_PEAK        80       // A 경계 히스테리시스(이탈 = A - 이값)

// ---------------- 보드 간 UART (양 보드 공통) ----------------
// SoftwareSerial(RX, TX). 배선은 cross: 한쪽 TX -> 상대 RX.
#define LINK_RX_PIN      10
#define LINK_TX_PIN      11
#define LINK_BAUD        9600

#endif // LAYER_NOISE_BOARD_CONFIG_H
