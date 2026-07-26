/**
 * 위층 보드 v2 (COM11)  — 설계: docs/v2-설계.md
 * 2구간(조용함/시끄러움), 버튼 매트릭스, 카운트 동기화, 확인 채널(요구9).
 * 빌드: --library firmware/vendor/DFRobot_LcdDisplay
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
#define PIEZO_PIN A0
#define LCD_ADDR 0x2C
#define BTN_CONFIRM 6         // 위층 감사 버튼(D6): 2회 짧게 클릭(더블클릭) → 아래층 확인(요구9)
#define DOUBLECLICK_MS 400    // 더블클릭 인정 간격

#define NOISE_FULLSCALE 500
#define NOISE_THRESHOLD 50    // level>=50 => 시끄러움 (단일 임계치 2구간)
#define LEVEL_ATTACK 18
#define LEVEL_DECAY 1
#define MSG_HOLD_MS 4000UL
#define PIEZO_TICK_MS 30
#define LCD_REFRESH_MS 150
#define BASELINE_SAMPLES 200
#define DEBOUNCE_MS 30
#define ACK_TIMEOUT 300
#define MAX_RETRY 3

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

// ---- 상태 ----
long baseline=0;
int  winPeak=0, level=0;
uint16_t cA=0, cB=0, cC=0;        // 알림/요청/감사 카운트
bool interactionHappened=false;   // A/B 수락됨 → 감사(C) 가능
bool thanksReceived=false;        // C 수락됨 → 위층A 확인 가능
unsigned long msgUntil=0;
char msgType=0;
uint8_t lastSeq=255;              // 마지막 처리 명령 seq(중복 방지)
unsigned long lastCmdMs=0;        // 마지막 처리 시각(시간창 중복판정)
char lastAck[40]="";

int cfStable=HIGH, cfLast=HIGH; unsigned long cfChange=0, lastClickMs=0;

// ---- 프레임(쉼표 구분 본문) ----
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

// ---- LED (버튼색 > 빨강 > 소등) ----
uint32_t curColor=0xFFFFFFFE;
void setLed(uint8_t r,uint8_t g,uint8_t b){
  uint32_t c=strip.Color(r,g,b);
  if(c==curColor)return; curColor=c;
  for(uint16_t i=0;i<LED_COUNT;i++) strip.setPixelColor(i,c);
  strip.show();
}
void setLedBtn(char t){
  if(t=='A') setLed(60,45,0);
  else if(t=='B') setLed(35,0,50);
  else setLed(0,55,0);
}

// ---- LCD (위젯 1회 구성, 전환은 update 만 → cleanScreen 없이 즉시) ----
void uiCard(int x,int y,int w,int h,uint32_t fc){ lcd.drawRect(x,y,w,h,2,0xE2E6EC,1,fc,12); }

uint8_t hdrRectId=0, hdrTitleId=0, barId=0, statusId=0, cntId=0, coverId=0;
int curZone=-2;

void drawCountStr(bool create){
  char buf[40]; snprintf(buf,sizeof(buf),"알림 %u   요청 %u",(unsigned)cA,(unsigned)cB);
  if(create) cntId=lcd.drawString(24,196,buf,1,C_MUTE);
  else lcd.updateString(cntId,24,196,buf,1,C_MUTE);
}
// 플래시 문자열(UTF-8)을 24px 폰트로 그릴 때 중앙정렬 x 계산 (한글 전각24/ASCII 반각12)
int centerXP(const __FlashStringHelper* fs){
  PGM_P p = reinterpret_cast<PGM_P>(fs); int w=0; uint8_t c;
  while((c=pgm_read_byte(p++))){ if(c<0x80) w+=12; else { w+=24; p+=2; } }
  int x=(320-w)/2; return x<0?0:x;
}
void setHeader(uint32_t bg, const __FlashStringHelper* title){
  lcd.updateRect(hdrRectId,0,0,320,46,0,bg,1,bg,0);
  lcd.updateString(hdrTitleId,14,12,title,0,WHITE);
}
// 페이지 1회 구성 (cleanScreen 은 여기서만). 덮개=투명, 그 위에 상태/메시지.
void buildPage(){
  link.stopListening();
  lcd.setBackgroundColor(C_BG); lcd.cleanScreen();
  hdrRectId=lcd.drawRect(0,0,320,46,0,C_NAVY,1,C_NAVY,0);
  hdrTitleId=lcd.drawString(14,12,F("위층 · 소음 모니터"),0,WHITE);
  lcd.drawString(24,58,F("소음 지수"),0,C_INK);
  uiCard(16,92,288,44,C_CARD);
  barId=lcd.creatBar(24,100,272,28,C_BLUE);
  lcd.setBarValue(barId, level);
  drawCountStr(true);
  coverId=lcd.drawRect(0,48,320,192,0,C_BG,0,C_BG,0);   // 메시지 덮개(평상=투명 fill0)
  statusId=lcd.drawString(20,150,F("조용함"),1,C_BLUE);  // 덮개 위(상태/메시지). fontSize1=큰글씨
  link.listen();
  curZone=0;
}
// 평상 zone 문구/색 — 변할 때만 update
void applyZone(int z){
  if(z==curZone) return;
  curZone=z;
  uint32_t col=z>=1?C_RED:C_BLUE;
  lcd.updateString(statusId,20,150, z>=1?F("시끄러움"):F("조용함"),1,col);
  lcd.updateBar(barId,24,100,272,28,col);
}
// 메시지 오버레이: 덮개 불투명 + 헤더색/제목 + 메시지(상태줄 위치)
void showOverlay(uint32_t hdr, const __FlashStringHelper* title, const __FlashStringHelper* msg){
  lcd.updateRect(coverId,0,48,320,192,0,C_BG,1,C_BG,0);   // 1) 본문 가림(필수)
  lcd.updateString(statusId, centerXP(msg), 150, msg, 1, hdr);  // 2) 메시지 먼저(체감 지연↓)
  setHeader(hdr, title);                                   // 3) 헤더는 나중
}
void hideOverlay(){
  lcd.updateRect(coverId,0,48,320,192,0,C_BG,0,C_BG,0);   // 투명 → 본문 복원
  setHeader(C_NAVY, F("위층 · 소음 모니터"));
}

// ---- 아래층 명령 처리 (C 메시지) ----
void onCommand(){
  // fld: 0="C" 1=type 2=seq 3=cA 4=cB 5=cC
  if(nfld<6) return;
  char type=fld[1][0];
  uint8_t seq=(uint8_t)f2u(2);
  mergeCounts(f2u(3),f2u(4),f2u(5));
  // 중복(재전송) → 같은 seq 가 1.5s 내 재도착한 경우만. 그 외(재부팅 후 seq 충돌)는 정상 처리.
  if(seq==lastSeq && (millis()-lastCmdMs)<1500){ sendBody(lastAck); return; }
  lastSeq=seq; lastCmdMs=millis();
  bool loud = level>=NOISE_THRESHOLD;
  char res='R';
  if(type=='A'){ if(loud){ res='A'; cA++; interactionHappened=true; msgType='A'; msgUntil=millis()+MSG_HOLD_MS; } }
  else if(type=='B'){ if(loud){ res='A'; cB++; interactionHappened=true; msgType='B'; msgUntil=millis()+MSG_HOLD_MS; } }
  else if(type=='C'){ if(interactionHappened){ res='A'; cC++; interactionHappened=false; thanksReceived=true; msgType='C'; msgUntil=millis()+MSG_HOLD_MS; } }
  snprintf(lastAck,sizeof(lastAck),"K,%c,%c,%u,%u,%u", type,res,(unsigned)cA,(unsigned)cB,(unsigned)cC);
  sendBody(lastAck);
}

// ---- 위층 버튼 A → 아래층 확인 전송(요구9) ----
uint8_t zseq=1;
bool sendConfirm(){   // 아래층 'z' ACK 수신 시 true
  char tx[40]; snprintf(tx,sizeof(tx),"Z,%u,%u,%u,%u",(unsigned)zseq,(unsigned)cA,(unsigned)cB,(unsigned)cC);
  for(uint8_t att=0; att<=MAX_RETRY; att++){
    sendBody(tx);
    unsigned long t0=millis();
    while(millis()-t0<ACK_TIMEOUT){
      wdt_reset();
      if(pollFrame()){ splitBody();
        if(fld[0][0]=='z'){ mergeCounts(f2u(1),f2u(2),f2u(3)); zseq++; return true; }
        else if(fld[0][0]=='C'){ onCommand(); }
      }
    }
  }
  zseq++;
  return false;
}

void setup(){
  Serial.begin(115200);
  link.begin(LINK_BAUD);
  strip.begin(); strip.setBrightness(LED_BRIGHT); setLed(0,0,0);
  pinMode(BTN_CONFIRM, INPUT_PULLUP); cfStable=digitalRead(BTN_CONFIRM); cfLast=cfStable;
  Wire.begin(); Wire.setWireTimeout(25000,true);
  lcd.begin(); lcd.cleanScreen();
  Serial.println(F("=== UPPER v2 ==="));
  long s=0; for(int i=0;i<BASELINE_SAMPLES;i++){ s+=analogRead(PIEZO_PIN); delay(1);} baseline=s/BASELINE_SAMPLES;
  buildPage();
  wdt_enable(WDTO_4S);
}

void loop(){
  wdt_reset();
  unsigned long now=millis();

  int raw=analogRead(PIEZO_PIN); int dev=raw-(int)baseline; if(dev<0)dev=-dev; if(dev>winPeak)winPeak=dev;

  if(pollFrame()){ splitBody(); if(fld[0][0]=='C') onCommand(); }

  static unsigned long lastTick=0;
  if(now-lastTick>=PIEZO_TICK_MS){
    lastTick=now;
    int norm=(int)((long)winPeak*100/NOISE_FULLSCALE); if(norm>100)norm=100;
    if(norm>level){ level+=LEVEL_ATTACK; if(level>norm)level=norm; } else { level-=LEVEL_DECAY; if(level<0)level=0; }
    winPeak=0;
  }

  int zone = level>=NOISE_THRESHOLD ? 1 : 0;
  bool msgActive=(now<msgUntil);

  // 위층 감사 버튼(D6) 더블클릭 → 확인 전송 (thanksReceived 일 때만)
  { int r=digitalRead(BTN_CONFIRM);
    if(r!=cfLast){ cfLast=r; cfChange=now; }
    if((now-cfChange)>=DEBOUNCE_MS && r!=cfStable){
      cfStable=r;
      if(r==LOW){   // 눌림 엣지
        if(now-lastClickMs<=DOUBLECLICK_MS){ lastClickMs=0; if(thanksReceived && sendConfirm()) thanksReceived=false; }
        else lastClickMs=now;
      }
    } }

  // LED: 버튼색 > 빨강(시끄러움) > 소등(IDLE)
  if(msgActive)    setLedBtn(msgType);
  else if(zone>=1) setLed(60,0,0);
  else             setLed(0,0,0);

  // LCD: 메시지=덮개 켜고 헤더+메시지만. 복귀=덮개 끄면 본문 복원. (cleanScreen 없음)
  static bool wasMsg=false; static char drawnMsg=0;
  if(msgActive){
    if(!wasMsg || msgType!=drawnMsg){
      wasMsg=true; drawnMsg=msgType;
      uint32_t col = msgType=='A'?C_YEL:(msgType=='B'?C_PUR:C_GRN);
      showOverlay(col, msgType=='A'?F("아래층 · 알림"):(msgType=='B'?F("아래층 · 요청"):F("아래층 · 감사")),
                       msgType=='A'?F("조금만 조심해 주세요"):(msgType=='B'?F("잠시만 함께 배려해 주세요"):F("배려해 주셔서 감사합니다.")));
    }
  } else {
    if(wasMsg){ wasMsg=false; hideOverlay(); curZone=-2; }
    applyZone(zone);
    static unsigned long lastLcd=0;
    if(now-lastLcd>=LCD_REFRESH_MS){ lastLcd=now; lcd.setBarValue(barId, level); }  // 메시지 중엔 게이지 갱신 생략(가려짐)
    static uint16_t pA=0xFFFF,pB=0xFFFF;
    if(cA!=pA||cB!=pB){ pA=cA; pB=cB; drawCountStr(false); }
  }
}
