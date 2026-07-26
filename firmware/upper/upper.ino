/**
 * 위층 보드 통합 펌웨어 (COM39)
 * ============================================================
 * 역할: 자기 진동 감지 + 아래층 버튼 명령 수신/판정 + LED/LCD 출력.
 * HW: 피에조 A0, NeoPixel D7(18px), DFR0997 LCD I2C 0x2C, 링크 D10(RX)/D11(TX).
 *     (VIBE D8 / 부저 D9 는 이번엔 미사용 — 핀만 예약)
 *
 * 모듈테스트 확정값 반영 (firmware/common/board_config.h 미러):
 *   피에조: baseline 자동보정, peak=|raw-baseline|. 임계치 B=100, A=400, FULLSCALE=500.
 *   버튼/LCD/링크/색매핑은 M1~M6 확정.
 *
 * M6 통합 규칙 준수:
 *   - NeoPixel show() 는 색이 "바뀔 때만" 호출(핫루프 금지).
 *   - 링크는 ACK/재전송 기반. 수신측은 재전송 중복 억제(dedup).
 *
 * 로직(docs/04):
 *   - peak>A → 자기경고(빨강 LED + LCD 경고배경). afterglow 2s.
 *   - peak>B → "최근 소음정황" 플래그 15s 유지(무고방지 게이트).
 *   - 아래층 A(알림): 게이트 OPEN일 때만 수락(노랑+문구), 아니면 거절.
 *   - 아래층 B(요청)/C(감사): 무조건 수락.
 *   - LCD 기본 "소음 지수" 게이지. 우선순위 ALERT > MESSAGE > GAUGE.
 */
#include <SoftwareSerial.h>
#include <Adafruit_NeoPixel.h>
#include "DFRobot_LcdDisplay.h"
#include <avr/wdt.h>

// ---------- 핀/상수 (board_config.h 미러) ----------
#define LINK_RX 10
#define LINK_TX 11
#define LINK_BAUD 9600
#define LED_PIN 7
#define LED_COUNT 18
#define LED_BRIGHT 60
#define PIEZO_PIN A0
#define LCD_ADDR 0x2C

// ===== 소음 지수: 게이지 level(0~100) 하나로 통일. zone = level 의 1/3 구간 =====
//   peak(원시) -> level(0~100, 감쇠) -> 게이지바 = level, zone = level 의 1/3씩.
//   이러면 게이지와 status(조용/소음있음/시끄러움)가 항상 일치.
#define NOISE_FULLSCALE 500   // peak 500 => level 100%. 강타 peak~1000은 캡.
#define ZONE1_LEVEL 33        // 1/3: 조용 -> 소음있음
#define ZONE2_LEVEL 66        // 2/3: 소음있음 -> 시끄러움
#define LEVEL_DECAY 1         // 30ms 틱당 하강량(=100→0 약 3초 글라이드)
#define LEVEL_ATTACK 18       // 30ms 틱당 최대 상승량(슬루율 제한). 단발 억제+지속소음 도달
#define MSG_HOLD_MS 4000UL   // 버튼색 유지시간(아래층과 동일해야 동기화 유지)
#define PIEZO_TICK_MS 30
#define LCD_REFRESH_MS 120
#define BASELINE_SAMPLES 200

#define ZONE_OF(lv) ((lv) < ZONE1_LEVEL ? 0 : ((lv) < ZONE2_LEVEL ? 1 : 2))

SoftwareSerial link(LINK_RX, LINK_TX);
Adafruit_NeoPixel strip(LED_COUNT, LED_PIN, NEO_GRB + NEO_KHZ800);
DFRobot_Lcd_IIC lcd(&Wire, LCD_ADDR);

// 메시지(docs/01)
// 3구간 스타일 타입 (자동 프로토타입보다 먼저 선언되도록 상단 배치). 문자열은 F()=플래시.
struct ZoneStyle { const __FlashStringHelper* text; uint32_t color; };

// ================= 프레임 송수신 (M6 검증본) =================
char rxbuf[16]; uint8_t rxlen = 0; bool inFrame = false;
uint8_t hexNib(uint8_t v){ return v<10 ? ('0'+v):('A'+v-10); }
int8_t unhex(char c){ if(c>='0'&&c<='9')return c-'0'; if(c>='A'&&c<='F')return c-'A'+10; if(c>='a'&&c<='f')return c-'a'+10; return -1; }
void sendFrame(char type, char arg){
  uint8_t ck=(uint8_t)type;
  link.print('<'); link.print(type);
  if(arg){ ck^=(uint8_t)arg; link.print(arg); }
  link.print('*'); link.print((char)hexNib((ck>>4)&0xF)); link.print((char)hexNib(ck&0xF));
  link.print('>'); link.print('\n');
}
bool pollFrame(char* outType, char* outArg){
  while(link.available()){
    char c=link.read();
    if(c=='<'){ inFrame=true; rxlen=0; continue; }
    if(!inFrame) continue;
    if(c=='>'||c=='\n'){
      inFrame=false;
      if(rxlen>=3){
        int star=-1; for(uint8_t i=0;i<rxlen;i++) if(rxbuf[i]=='*'){star=i;break;}
        if(star>=1 && star==rxlen-3){
          uint8_t ck=0; for(int i=0;i<star;i++) ck^=(uint8_t)rxbuf[i];
          int8_t hi=unhex(rxbuf[star+1]), lo=unhex(rxbuf[star+2]);
          if(hi>=0&&lo>=0&&ck==(uint8_t)((hi<<4)|lo)){ *outType=rxbuf[0]; *outArg=(star>=2)?rxbuf[1]:0; return true; }
        }
      }
      rxlen=0; continue;
    }
    if(rxlen<sizeof(rxbuf)-1) rxbuf[rxlen++]=c; else { inFrame=false; rxlen=0; }
  }
  return false;
}

// ================= LED (변화 시에만 show) =================
uint32_t curColor = 0xFFFFFFFE;   // 강제 첫 갱신
void setLed(uint8_t r,uint8_t g,uint8_t b){
  uint32_t c = strip.Color(r,g,b);
  if(c==curColor) return;
  curColor=c;
  for(uint16_t i=0;i<LED_COUNT;i++) strip.setPixelColor(i,c);
  strip.show();
}
// 버튼(메시지) 색: A 노랑 / B 보라 / C 초록 — 양쪽 보드 동일값
void setLedBtn(char t){
  if(t=='A') setLed(60,45,0);
  else if(t=='B') setLed(35,0,50);
  else setLed(0,55,0);
}

// ================= 상태 =================
long baseline=0;
int  winPeak=0;
int  level=0;                 // 소음 지수(0~100). 게이지바=이 값, zone=이 값의 1/3.
unsigned long msgUntil=0;           // 메시지 표시 시한
char msgType=0;                     // 현재 메시지 종류 A/B/C

enum LcdState { S_NONE, S_NORMAL, S_MESSAGE };
LcdState lcdState=S_NONE;
uint8_t barId=0, statusId=0, iconId=0;
int curZone=-1;        // 0 조용 / 1 소음있음 / 2 시끄러움 (현재 화면 accent)

// dedup
char lastCmd=0; unsigned long lastCmdMs=0;

void calibrate(){
  long s=0; for(int i=0;i<BASELINE_SAMPLES;i++){ s+=analogRead(PIEZO_PIN); delay(1);} baseline=s/BASELINE_SAMPLES;
}

// ---------- UI 팔레트/헬퍼 ----------
#define C_BG    0xF2F4F8
#define C_NAVY  0x1B2A4A
#define C_INK   0x222831
#define C_MUTE  0x8A94A6
#define C_YEL   0xF59F00
#define C_PUR   0x7048E8
#define C_GRN   0x2F9E44
#define C_RED   0xE03131
#define C_BLUE  0x1C7ED6
#define C_REDBG 0xFFE3E3
#define C_CARD  0xFFFFFF

void uiHeader(uint32_t bg, const __FlashStringHelper* title){
  lcd.drawRect(0, 0, 320, 46, 0, bg, 1, bg, 0);     // 상단 컬러 밴드
  lcd.drawString(14, 12, title, 0, WHITE);
}
void uiCard(int x, int y, int w, int h, uint32_t fillc){
  lcd.drawRect(x, y, w, h, 2, 0xE2E6EC, 1, fillc, 12);  // 라운드 카드
}

// ---- LCD 화면 그리기 (아이콘 없음, 문자열은 F()=플래시) ----
// 3구간: 0 조용(초록) / 1 소음있음(노랑) / 2 시끄러움(빨강)
ZoneStyle zoneStyle(int z){
  if(z>=2){ ZoneStyle s={ F("시끄러워요!"),  C_RED }; return s; }
  if(z>=1){ ZoneStyle s={ F("소음이 있어요"), C_YEL }; return s; }
  ZoneStyle s={ F("조용해요"), C_BLUE }; return s;
}

// 평상 화면: 헤더 + 큰 상태문구 + "소음 지수" 라벨 + 게이지바. 배경 항상 밝게.
// 본문: 상단 "소음 지수" / 중앙 게이지 / 하단 상태문구
void drawNormal(){
  ZoneStyle s = zoneStyle(curZone<0?0:curZone);
  link.stopListening();                                    // I2C 중 링크 RX 차단(충돌 방지)
  lcd.setBackgroundColor(C_BG); lcd.cleanScreen();
  uiHeader(C_NAVY, F("위층 · 소음 모니터"));
  lcd.drawString(24, 64, F("소음 지수"), 0, C_INK);        // 상단 라벨
  uiCard(16, 108, 288, 48, C_CARD);                        // 중앙 게이지
  barId    = lcd.creatBar(24, 118, 272, 28, s.color);
  lcd.setBarValue(barId, level);
  statusId = lcd.drawString(24, 186, s.text, 0, s.color);  // 하단 상태
  link.listen();
}
// 구간 변할 때만 문구색/바색 제자리 교체
void applyZone(int z){
  if(z==curZone) return;
  curZone=z;
  ZoneStyle s = zoneStyle(z);
  lcd.updateString(statusId, 24, 186, s.text, 0, s.color);
  lcd.updateBar(barId, 24, 118, 272, 28, s.color);
}
void drawMessage(){
  uint32_t col; const __FlashStringHelper* m; const __FlashStringHelper* tag;
  if(msgType=='A'){ col=C_YEL; m=F("조금만 조심해 주세요"); tag=F("아래층 · 알림"); }
  else if(msgType=='B'){ col=C_PUR; m=F("잠시만 함께 배려해 주세요"); tag=F("아래층 · 요청"); }
  else { col=C_GRN; m=F("배려해 주셔서 감사합니다"); tag=F("아래층 · 감사"); }
  link.stopListening();
  lcd.setBackgroundColor(C_BG); lcd.cleanScreen();
  uiHeader(col, tag);
  uiCard(10, 104, 300, 80, C_CARD);
  lcd.drawString(20, 134, m, 0, C_INK);
  link.listen();
}

void setup(){
  Serial.begin(115200);
  link.begin(LINK_BAUD);
  strip.begin(); strip.setBrightness(LED_BRIGHT); setLed(15,15,15);
  Wire.begin();
  Wire.setWireTimeout(25000, true);   // I2C 25ms 타임아웃 + TWI 자동리셋 (멈춤 방지)
  lcd.begin(); lcd.cleanScreen();
  Serial.println(F("=== UPPER (위층) ==="));
  Serial.println(F("piezo 보정중...")); calibrate();
  Serial.print(F("baseline=")); Serial.println(baseline);
  lcdState=S_NORMAL; curZone=0; drawNormal();
  wdt_enable(WDTO_4S);                 // 워치독: 4초 내 루프 미복귀 시 자동 리셋
}

void handleCommand(char t, char a){
  unsigned long now=millis();
  // dedup: 같은 명령 120ms 내 재도착 → 재ACK만(재동작 억제)
  bool dup = (t==lastCmd && (now-lastCmdMs)<120);
  lastCmd=t; lastCmdMs=now;

  if(t=='P'){ sendFrame('K','P'); return; }       // 핑

  if(t=='A'){
    if(ZONE_OF(level) >= 1){                        // 게이트: 현재 게이지가 소음있음(1/3)+ 일 때만
      sendFrame('K','A');
      if(!dup){ msgType='A'; msgUntil=now+MSG_HOLD_MS; }
    } else {
      sendFrame('R','A');                          // 무고방지 거절 (소음 정황 없음)
    }
    return;
  }
  if(t=='B'){ sendFrame('K','B'); if(!dup){ msgType='B'; msgUntil=now+MSG_HOLD_MS; } return; }
  if(t=='C'){ sendFrame('K','C'); if(!dup){ msgType='C'; msgUntil=now+MSG_HOLD_MS; } return; }
}

void loop(){
  wdt_reset();                  // 워치독 갱신(루프 정상 동작 표시)
  unsigned long now=millis();

  // 1) 피에조 빠른 샘플
  int raw=analogRead(PIEZO_PIN);
  int dev=raw-(int)baseline; if(dev<0)dev=-dev;
  if(dev>winPeak) winPeak=dev;

  // 2) 링크 수신
  char t,a;
  if(pollFrame(&t,&a)) handleCommand(t,a);

  // 3) 30ms 틱: level 갱신(피크는 즉시 반영, 이후 완만히 감쇠)
  static unsigned long lastTick=0;
  if(now-lastTick>=PIEZO_TICK_MS){
    lastTick=now;
    // 슬루율 제한: 상승은 틱당 최대 LEVEL_ATTACK, 하강은 LEVEL_DECAY(=1)만.
    //   → 강타 중 0으로 떨어지는 윈도우가 있어도 level 은 1씩만 내려가 평균처럼 끌려가지 않음.
    //   단발 스파이크는 +ATTACK 한 번뿐(구간 안 튐), 지속/연속 진동은 누적되어 시끄러움 도달.
    int norm=(int)((long)winPeak*100/NOISE_FULLSCALE); if(norm>100)norm=100;
    if(norm>level){ level+=LEVEL_ATTACK; if(level>norm) level=norm; }
    else          { level-=LEVEL_DECAY;  if(level<0)    level=0;   }
    winPeak=0;
  }

  // 4) 상태 도출: zone = 게이지 level 의 1/3 구간 (게이지와 status 항상 일치). MESSAGE > NORMAL.
  int  zone = ZONE_OF(level);
  bool msgActive=(now<msgUntil);
  LcdState want = msgActive ? S_MESSAGE : S_NORMAL;

  // 4b) 아래층 네오픽셀 상태공유: 구간 변할 때 + 1.5s 주기로 '<N{zone}>' 송신(무ACK)
  static int lastTxZone=-1; static unsigned long lastZoneTx=0;
  if(zone!=lastTxZone || now-lastZoneTx>=1500){ lastTxZone=zone; lastZoneTx=now; sendFrame('N', '0'+zone); }

  // LED: 버튼색(메시지) 우선, 아니면 zone 색. 아래층과 동일 규칙 → 동기화.
  if(msgActive)    setLedBtn(msgType);  // 알림 노랑 / 요청 보라 / 감사 초록 (수락 시)
  else if(zone>=2) setLed(60,0,0);      // 시끄러움 빨강
  else if(zone>=1) setLed(45,30,0);     // 소음있음 노랑
  else             setLed(40,40,40);    // 조용(IDLE) 흰색

  // LCD: 상태 전환 시에만 전체 재그리기
  if(want!=lcdState){
    lcdState=want;
    if(want==S_NORMAL){ curZone=zone; drawNormal(); }
    else drawMessage();
  }

  // 5) NORMAL 화면: 구간 accent + 게이지 값을 제자리 갱신 (cleanScreen 없음)
  static unsigned long lastLcd=0;
  if(lcdState==S_NORMAL){
    applyZone(zone);
    if(now-lastLcd>=LCD_REFRESH_MS){ lastLcd=now; lcd.setBarValue(barId, level); }
  }
}
