/**
 * 아래층 보드 통합 펌웨어 (COM43)
 * ============================================================
 * 역할: 버튼 A/B/C 입력 → 위층으로 명령 송신(ACK/재전송) → 로컬 LCD/LED 피드백.
 * HW: 버튼 D4/D5/D6(active-low, INPUT_PULLUP), NeoPixel D7(18px),
 *     DFR0997 LCD I2C 0x2C, 링크 D10(RX)/D11(TX).
 *
 * 버튼(docs/01,03):
 *   A 알림 → '<A>'  : 위층이 무고방지 게이트로 수락(K)/거절(R)
 *   B 요청 → '<B>'  : 무조건 수락
 *   C 감사 → '<C>'  : 무조건 수락
 *
 * M6 규칙: show()는 변화 시에만. 송신은 ACK/재전송(최대 3회).
 */
#include <SoftwareSerial.h>
#include <Adafruit_NeoPixel.h>
#include "DFRobot_LcdDisplay.h"
#include <avr/wdt.h>

#define LINK_RX 10
#define LINK_TX 11
#define LINK_BAUD 9600
#define LED_PIN 7
#define LED_COUNT 18
#define LED_BRIGHT 60
#define LCD_ADDR 0x2C

#define BTN_A 4
#define BTN_B 5
#define BTN_C 6
#define BTN_PRESSED LOW
#define DEBOUNCE_MS 30
#define ACK_TIMEOUT 300
#define MAX_RETRY 3
#define MSG_HOLD_MS 4000UL

SoftwareSerial link(LINK_RX, LINK_TX);
Adafruit_NeoPixel strip(LED_COUNT, LED_PIN, NEO_GRB + NEO_KHZ800);
DFRobot_Lcd_IIC lcd(&Wire, LCD_ADDR);

// ================= 프레임 (M6 검증본) =================
char rxbuf[16]; uint8_t rxlen=0; bool inFrame=false;
uint8_t hexNib(uint8_t v){ return v<10?('0'+v):('A'+v-10); }
int8_t unhex(char c){ if(c>='0'&&c<='9')return c-'0'; if(c>='A'&&c<='F')return c-'A'+10; if(c>='a'&&c<='f')return c-'a'+10; return -1; }
void sendFrame(char type,char arg){
  uint8_t ck=(uint8_t)type;
  link.print('<'); link.print(type);
  if(arg){ ck^=(uint8_t)arg; link.print(arg); }
  link.print('*'); link.print((char)hexNib((ck>>4)&0xF)); link.print((char)hexNib(ck&0xF));
  link.print('>'); link.print('\n');
}
bool pollFrame(char* outType,char* outArg){
  while(link.available()){
    char c=link.read();
    if(c=='<'){ inFrame=true; rxlen=0; continue; }
    if(!inFrame) continue;
    if(c=='>'||c=='\n'){
      inFrame=false;
      if(rxlen>=3){
        int star=-1; for(uint8_t i=0;i<rxlen;i++) if(rxbuf[i]=='*'){star=i;break;}
        if(star>=1&&star==rxlen-3){
          uint8_t ck=0; for(int i=0;i<star;i++) ck^=(uint8_t)rxbuf[i];
          int8_t hi=unhex(rxbuf[star+1]),lo=unhex(rxbuf[star+2]);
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
uint32_t curColor=0xFFFFFFFE;
void setLed(uint8_t r,uint8_t g,uint8_t b){
  uint32_t c=strip.Color(r,g,b);
  if(c==curColor) return;
  curColor=c;
  for(uint16_t i=0;i<LED_COUNT;i++) strip.setPixelColor(i,c);
  strip.show();
}
// 위층에서 공유받은 소음 구간을 네오픽셀로 (평상시). 0 조용/1 소음/2 시끄러움.
int sharedZone=0;
void ledZone(int z){
  if(z>=2) setLed(60,0,0);        // 시끄러움 빨강
  else if(z>=1) setLed(45,30,0);  // 소음있음 노랑
  else setLed(40,40,40);          // 조용(IDLE) 흰색 — 위층과 통일
}
// 버튼(메시지) 색: A 노랑 / B 보라 / C 초록 — 위층과 동일값
char ledMsgType=0;                // 버튼 수락 시 색 종류(A/B/C), 0=없음
void setLedBtn(char t){
  if(t=='A') setLed(60,45,0);
  else if(t=='B') setLed(35,0,50);
  else setLed(0,55,0);
}

// ================= LCD =================
// ---------- UI 팔레트/헬퍼 ----------
#define C_BG    0xF2F4F8
#define C_NAVY  0x1B2A4A
#define C_INK   0x222831
#define C_YEL   0xF59F00
#define C_PUR   0x7048E8
#define C_GRN   0x2F9E44
#define C_RED   0xE03131
#define C_CARD  0xFFFFFF

void uiHeader(uint32_t bg, const __FlashStringHelper* title){
  lcd.drawRect(0, 0, 320, 46, 0, bg, 1, bg, 0);
  lcd.drawString(14, 12, title, 0, WHITE);
}
void uiCard(int x, int y, int w, int h, uint32_t fillc){
  lcd.drawRect(x, y, w, h, 2, 0xE2E6EC, 1, fillc, 12);
}
// 메뉴 행: 좌측 컬러 스트라이프 + 라벨 (알파벳/아이콘 없음)
void uiBtnRow(int y, uint32_t col, const __FlashStringHelper* label){
  uiCard(12, y, 296, 50, C_CARD);
  lcd.drawRect(12, y, 10, 50, 0, col, 1, col, 0);   // 좌측 컬러 스트라이프
  lcd.drawString(44, y+14, label, 0, C_INK);
}

void lcdIdle(){
  link.stopListening();                              // I2C 중 링크 RX 차단(충돌→크래시 방지)
  lcd.setBackgroundColor(C_BG); lcd.cleanScreen();
  uiHeader(C_NAVY, F("아래층 월패드"));
  uiBtnRow(58,  C_YEL, F("알림"));
  uiBtnRow(116, C_PUR, F("요청"));
  uiBtnRow(174, C_GRN, F("감사"));
  link.listen();
}
void drawResult(uint32_t col, const __FlashStringHelper* title, const __FlashStringHelper* msg){
  link.stopListening();
  lcd.setBackgroundColor(C_BG); lcd.cleanScreen();
  uiHeader(col, title);
  uiCard(10, 100, 300, 82, C_CARD);
  lcd.drawString(20, 132, msg, 0, C_INK);
  link.listen();
}

// ================= 버튼 =================
const uint8_t BTN_PIN[3]={BTN_A,BTN_B,BTN_C};
const char    BTN_TYPE[3]={'A','B','C'};
int  stableState[3], lastRaw[3];
unsigned long lastChange[3];

unsigned long msgUntil=0;   // 결과 표시 시한
bool idleShown=false;

// 명령 송신 + ACK/재전송. 0=수락(K), 1=거절(R), 2=실패
int sendCommand(char type){
  for(uint8_t attempt=0; attempt<=MAX_RETRY; attempt++){
    sendFrame(type,0);
    unsigned long t0=millis();
    while(millis()-t0<ACK_TIMEOUT){
      wdt_reset();                  // 재전송 대기 중에도 워치독 갱신
      char rt,ra;
      if(pollFrame(&rt,&ra)){
        if(rt=='K'&&ra==type) return 0;
        if(rt=='R'&&ra==type) return 1;
      }
    }
  }
  return 2;
}

void onButton(char type){
  int r=sendCommand(type);
  unsigned long now=millis();
  msgUntil=now+MSG_HOLD_MS; idleShown=false;

  // 버튼색은 "수락(K)" 시에만 설정 → 거절/오류는 zone 색 유지. LED는 loop 에서 통합 적용.
  if(type=='A'){
    if(r==0){ ledMsgType='A'; drawResult(C_YEL, F("알림 전송"), F("알림을 전달했어요")); }
    else if(r==1){ ledMsgType=0; drawResult(C_RED, F("전송 보류"), F("위층 소음 정황이 없어요")); }
    else { ledMsgType=0; drawResult(C_RED, F("통신 오류"), F("다시 시도해 주세요")); }
  } else if(type=='B'){
    if(r==2){ ledMsgType=0; drawResult(C_RED, F("통신 오류"), F("다시 시도해 주세요")); }
    else { ledMsgType='B'; drawResult(C_PUR, F("요청 전송"), F("요청을 전달했어요")); }
  } else { // C
    if(r==2){ ledMsgType=0; drawResult(C_RED, F("통신 오류"), F("다시 시도해 주세요")); }
    else { ledMsgType='C'; drawResult(C_GRN, F("감사 전송"), F("감사를 전달했어요")); }
  }
}

void setup(){
  Serial.begin(115200);
  link.begin(LINK_BAUD);
  strip.begin(); strip.setBrightness(LED_BRIGHT); setLed(15,15,15);
  for(uint8_t i=0;i<3;i++){ pinMode(BTN_PIN[i],INPUT_PULLUP); int v=digitalRead(BTN_PIN[i]); stableState[i]=v; lastRaw[i]=v; lastChange[i]=0; }
  Wire.begin();
  Wire.setWireTimeout(25000, true);   // I2C 25ms 타임아웃 + TWI 자동리셋 (멈춤 방지)
  lcd.begin(); lcd.cleanScreen();
  Serial.println(F("=== LOWER (아래층) ==="));
  lcdIdle(); idleShown=true; ledZone(sharedZone);
  wdt_enable(WDTO_4S);                 // 워치독: 4초 내 루프 미복귀 시 자동 리셋
}

void loop(){
  wdt_reset();                  // 워치독 갱신
  unsigned long now=millis();

  // 위층 상태공유 수신 → sharedZone 갱신 (LED 적용은 아래 통합 결정)
  { char t,a;
    if(pollFrame(&t,&a)){
      if(t=='N'){ int z=a-'0'; if(z>=0&&z<=2) sharedZone=z; }
    } }

  // 버튼 스캔(디바운스) → 눌림 엣지에서 동작
  for(uint8_t i=0;i<3;i++){
    int r=digitalRead(BTN_PIN[i]);
    if(r!=lastRaw[i]){ lastRaw[i]=r; lastChange[i]=now; }
    if((now-lastChange[i])>=DEBOUNCE_MS && r!=stableState[i]){
      stableState[i]=r;
      if(r==BTN_PRESSED) onButton(BTN_TYPE[i]);   // 눌림 순간
    }
  }

  // 결과 표시 후 평상 복귀 (LCD)
  if(!idleShown && now>=msgUntil){
    lcdIdle(); idleShown=true;
  }

  // LED 통합 결정: 버튼색(메시지) 우선, 아니면 zone 색 (위층과 동일 규칙 → 동기화)
  if(now<msgUntil && ledMsgType) setLedBtn(ledMsgType);
  else                            ledZone(sharedZone);
}
