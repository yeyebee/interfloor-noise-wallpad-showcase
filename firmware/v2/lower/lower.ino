/**
 * 아래층 보드 v2 (COM43)  — 설계: docs/v2-설계.md
 * 버튼 A/B/C 송신 + 카운트 동기화 + 확인(요구9) 수신.
 * 네오픽셀: 동기화/IDLE 흰색 제거. 평상 소등. 요구9 확인 수신 시에만 초록.
 * 소음지수 데코 페이지(피에조 미연결). 빌드: --library firmware/vendor/DFRobot_LcdDisplay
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

#define C_BG 0xF2F4F8
#define C_NAVY 0x1B2A4A
#define C_INK 0x222831
#define C_MUTE 0x8A94A6
#define C_YEL 0xF59F00
#define C_PUR 0x7048E8
#define C_GRN 0x2F9E44
#define C_RED 0xE03131
#define C_BLUE 0x1C7ED6
#define C_CARD 0xFFFFFF

uint16_t cA=0, cB=0, cC=0;
uint8_t seq=1;             // 명령 seq(새 누름마다 증가)
uint8_t lastZseq=0;        // 확인 중복 방지
unsigned long displayUntil=0;   // 오버레이(결과/확인) 표시 시한
unsigned long greenUntil=0;     // 확인 초록 LED 시한
bool idleShown=false;

// ---- 프레임 ----
char rxbuf[40]; uint8_t rxlen=0; bool inFrame=false;
char body[40];
char* fld[7]; uint8_t nfld=0;
uint8_t hexNib(uint8_t v){ return v<10?('0'+v):('A'+v-10); }
int8_t unhex(char c){ if(c>='0'&&c<='9')return c-'0'; if(c>='A'&&c<='F')return c-'A'+10; if(c>='a'&&c<='f')return c-'a'+10; return -1; }
void sendBody(const char* b){
  uint8_t ck=0; for(const char* p=b;*p;p++) ck^=(uint8_t)*p;
  link.print('<'); link.print(b); link.print('*');
  link.print((char)hexNib((ck>>4)&0xF)); link.print((char)hexNib(ck&0xF));
  link.print('>'); link.print('\n');
}
bool pollFrame(){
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
          if(hi>=0&&lo>=0&&ck==(uint8_t)((hi<<4)|lo)){ memcpy(body,rxbuf,star); body[star]=0; return true; }
        }
      }
      rxlen=0; continue;
    }
    if(rxlen<sizeof(rxbuf)-1) rxbuf[rxlen++]=c; else { inFrame=false; rxlen=0; }
  }
  return false;
}
void splitBody(){
  nfld=0; char* p=body; fld[nfld++]=p;
  while(*p && nfld<7){ if(*p==','){ *p=0; fld[nfld++]=p+1; } p++; }
}
uint16_t f2u(uint8_t i){ return (i<nfld) ? (uint16_t)atoi(fld[i]) : 0; }
void mergeCounts(uint16_t a, uint16_t b, uint16_t c){ if(a>cA)cA=a; if(b>cB)cB=b; if(c>cC)cC=c; }

// ---- LED (평상 소등, 확인 시에만 초록) ----
uint32_t curColor=0xFFFFFFFE;
void setLed(uint8_t r,uint8_t g,uint8_t b){
  uint32_t c=strip.Color(r,g,b);
  if(c==curColor)return; curColor=c;
  for(uint16_t i=0;i<LED_COUNT;i++) strip.setPixelColor(i,c);
  strip.show();
}

// ---- LCD (위젯 1회 구성, 전환은 update 만 → cleanScreen 없이 즉시) ----
void uiCard(int x,int y,int w,int h,uint32_t fc){ lcd.drawRect(x,y,w,h,2,0xE2E6EC,1,fc,12); }

uint8_t hdrRectId=0, hdrTitleId=0, statusId=0, cntId=0, coverId=0;

void drawCountStr(bool create){
  char buf[40]; snprintf(buf,sizeof(buf),"알림 %u   요청 %u",(unsigned)cA,(unsigned)cB);
  if(create) cntId=lcd.drawString(24,196,buf,1,C_MUTE);
  else lcd.updateString(cntId,24,196,buf,1,C_MUTE);
}
// 플래시 문자열(UTF-8) 24px 중앙정렬 x (한글 전각24/ASCII 반각12)
int centerXP(const __FlashStringHelper* fs){
  PGM_P p = reinterpret_cast<PGM_P>(fs); int w=0; uint8_t c;
  while((c=pgm_read_byte(p++))){ if(c<0x80) w+=12; else { w+=24; p+=2; } }
  int x=(320-w)/2; return x<0?0:x;
}
void setHeader(uint32_t bg, const __FlashStringHelper* title){
  lcd.updateRect(hdrRectId,0,0,320,46,0,bg,1,bg,0);
  lcd.updateString(hdrTitleId,14,12,title,0,WHITE);
}
// 페이지 1회 구성 (cleanScreen 은 여기서만). 소음지수=데코(0/조용함 고정).
void buildPage(){
  link.stopListening();
  lcd.setBackgroundColor(C_BG); lcd.cleanScreen();
  hdrRectId=lcd.drawRect(0,0,320,46,0,C_NAVY,1,C_NAVY,0);
  hdrTitleId=lcd.drawString(14,12,F("아래층 · 소음 모니터"),0,WHITE);
  lcd.drawString(24,58,F("소음 지수"),0,C_INK);
  uiCard(16,92,288,44,C_CARD);
  uint8_t bid=lcd.creatBar(24,100,272,28,C_BLUE);
  lcd.setBarValue(bid,0);
  drawCountStr(true);
  coverId=lcd.drawRect(0,48,320,192,0,C_BG,0,C_BG,0);   // 메시지 덮개(평상=투명)
  statusId=lcd.drawString(20,150,F("조용함"),1,C_BLUE);  // 덮개 위. fontSize1=큰글씨
  link.listen();
}
// 오버레이(결과/확인): 덮개 불투명 + 헤더색/제목 + 메시지
void setOverlay(uint32_t col, const __FlashStringHelper* title, const __FlashStringHelper* msg){
  lcd.updateRect(coverId,0,48,320,192,0,C_BG,1,C_BG,0);   // 1) 본문 가림(필수)
  lcd.updateString(statusId, centerXP(msg), 150, msg, 1, col);  // 2) 메시지 먼저(체감 지연↓)
  setHeader(col, title);                                   // 3) 헤더는 나중
  displayUntil=millis()+MSG_HOLD_MS; idleShown=false;
}
// 평상 데코로 복귀 (덮개 투명 → 본문 복원)
void revertPage(){
  lcd.updateRect(coverId,0,48,320,192,0,C_BG,0,C_BG,0);
  setHeader(C_NAVY, F("아래층 · 소음 모니터"));
  lcd.updateString(statusId,20,150,F("조용함"),1,C_BLUE);
}

// ---- 버튼 ----
const uint8_t BTN_PIN[3]={BTN_A,BTN_B,BTN_C};
const char    BTN_TYPE[3]={'A','B','C'};
int stableState[3], lastRaw[3]; unsigned long lastChange[3];

// 확인 수신 처리 (위층 → 아래층, 요구9)
void onConfirm(){
  // fld: 0="Z" 1=zseq 2=cA 3=cB 4=cC
  uint8_t zs=(uint8_t)f2u(1);
  mergeCounts(f2u(2),f2u(3),f2u(4));
  char tx[32]; snprintf(tx,sizeof(tx),"z,%u,%u,%u",(unsigned)cA,(unsigned)cB,(unsigned)cC);
  sendBody(tx);                         // 항상 ACK(멱등)
  if(zs!=lastZseq){ lastZseq=zs;
    greenUntil=millis()+MSG_HOLD_MS;
    setLed(0,55,0);                     // 초록 점등
    drawCountStr(false);
    setOverlay(C_GRN, F("확인"), F("확인하였습니다."));   // displayUntil/idleShown 설정 포함
  }
}

// 명령 송신 + ACK/재전송. 반환 res: 'A' 수락 / 'R' 거절 / 'X' 실패
int sendCommand(char type){
  char tx[40]; snprintf(tx,sizeof(tx),"C,%c,%u,%u,%u,%u", type,(unsigned)seq,(unsigned)cA,(unsigned)cB,(unsigned)cC);
  int result='X';
  for(uint8_t att=0; att<=MAX_RETRY && result=='X'; att++){
    sendBody(tx);
    unsigned long t0=millis();
    while(millis()-t0<ACK_TIMEOUT){
      wdt_reset();
      if(pollFrame()){ splitBody();
        if(fld[0][0]=='K' && nfld>=6 && fld[1][0]==type){ mergeCounts(f2u(3),f2u(4),f2u(5)); result=fld[2][0]; break; }
        else if(fld[0][0]=='Z'){ onConfirm(); }
      }
    }
  }
  seq++; if(seq==0||seq==255) seq=1;
  return result;
}

void onButton(char type){
  int res=sendCommand(type);
  drawCountStr(false);   // 카운트 즉시 갱신
  // 아래층 LED 는 버튼으로 안 바뀜(요구7). 결과는 LCD(오버레이)로만.
  if(res=='A'){
    if(type=='A') setOverlay(C_YEL, F("알림 전송"), F("알림을 전달했어요"));
    else if(type=='B') setOverlay(C_PUR, F("요청 전송"), F("요청을 전달했어요"));
    else setOverlay(C_GRN, F("감사 전송"), F("감사를 전달했어요"));
  } else if(res=='R'){
    if(type=='C') setOverlay(C_RED, F("전송 보류"), F("먼저 요청해주세요"));
    else setOverlay(C_RED, F("전송 보류"), F("현재 소음 없음"));
  } else {
    setOverlay(C_RED, F("통신 오류"), F("다시 시도해 주세요"));
  }
}

void setup(){
  Serial.begin(115200);
  link.begin(LINK_BAUD);
  strip.begin(); strip.setBrightness(LED_BRIGHT); setLed(0,0,0);   // 평상 소등
  for(uint8_t i=0;i<3;i++){ pinMode(BTN_PIN[i],INPUT_PULLUP); int v=digitalRead(BTN_PIN[i]); stableState[i]=v; lastRaw[i]=v; lastChange[i]=0; }
  Wire.begin(); Wire.setWireTimeout(25000,true);
  lcd.begin(); lcd.cleanScreen();
  Serial.println(F("=== LOWER v2 ==="));
  buildPage(); idleShown=true;
  wdt_enable(WDTO_4S);
}

void loop(){
  wdt_reset();
  unsigned long now=millis();

  // 확인(Z) 비동기 수신
  if(pollFrame()){ splitBody(); if(fld[0][0]=='Z') onConfirm(); }

  // 버튼 스캔 → 눌림 엣지에서 동작
  for(uint8_t i=0;i<3;i++){
    int r=digitalRead(BTN_PIN[i]);
    if(r!=lastRaw[i]){ lastRaw[i]=r; lastChange[i]=now; }
    if((now-lastChange[i])>=DEBOUNCE_MS && r!=stableState[i]){
      stableState[i]=r;
      if(r==BTN_PRESSED) onButton(BTN_TYPE[i]);
    }
  }

  // 오버레이 종료 → 데코 복귀 (update 만, 즉시)
  if(!idleShown && now>=displayUntil){ revertPage(); idleShown=true; }

  // LED: 확인 초록 윈도우 동안만 초록, 그 외 소등
  if(now<greenUntil) setLed(0,55,0); else setLed(0,0,0);
}
