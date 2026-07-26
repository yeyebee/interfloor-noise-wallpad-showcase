/**
 * M6. 보드 간 UART 링크 테스트 (양 보드)
 * --------------------------------------------------------------
 * 목적 (docs/06 M6 + docs/03 프로토콜):
 *   - SoftwareSerial 9600, 프레임 '<' TYPE ARG '*' CK '>' \n + 체크섬 + ACK/재전송
 *   - *** NeoPixel show() 동시 구동 시 수신 무결성 *** (docs/02 핵심 함정 검증)
 *
 * 역할(컴파일 시 결정):
 *   - SENDER : -DLINK_SENDER 빌드. 주기적으로 A/B/C/P 송신, ACK 대기/재전송, 통계.
 *   - RECEIVER: (기본) 프레임 수신/체크섬 검증 후 K(ACK) 응답, 통계.
 *   두 보드에 각각 굽고 서로 연결(D11->D10, D10<-D11, GND 공통).
 *
 * 배선: SoftwareSerial RX=D10, TX=D11. NeoPixel DIN=D7(12px). GND 공통.
 * 디버그: 하드웨어 Serial 115200 (USB). 링크는 SoftwareSerial 9600.
 *
 * === M6 실측 결과 ===
 *   show()40ms + 송신700ms  : acked 17/17, retry 0, FAILED 0   (무손실)
 *   show()100Hz + 송신70ms  : retry 多, FAILED 0               (ACK재전송 100% 복구)
 *   show()매루프(0ms)       : recv 0, RX 완전붕괴               (금지)
 *   => 규칙: LED는 변화시에만 갱신, ACK/재전송 필수, 수신 dedup 필요.
 */

#include <SoftwareSerial.h>
#include <Adafruit_NeoPixel.h>

#define LINK_RX 10
#define LINK_TX 11
#define LINK_BAUD 9600

#define LED_PIN 7
#define LED_COUNT 12
#define LED_BRIGHT 50

// 고부하 스트레스 모드(-DLINK_STRESS): 송신 70ms 간격 + show() 매 루프
#ifdef LINK_STRESS
  #define LED_MS  10     // show() 100Hz 로 제한(경계 특성화). 0 이면 RX 완전붕괴 확인됨.
  #define SEND_MS 70
#else
  #define LED_MS  40
  #define SEND_MS 700
#endif

SoftwareSerial link(LINK_RX, LINK_TX);
Adafruit_NeoPixel strip(LED_COUNT, LED_PIN, NEO_GRB + NEO_KHZ800);

// ---------------- 프레임 송수신 (공통) ----------------
char     rxbuf[16];
uint8_t  rxlen = 0;
bool     inFrame = false;

uint8_t hexNibble(uint8_t v) { return v < 10 ? ('0' + v) : ('A' + v - 10); }
int8_t  unhex(char c) {
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'A' && c <= 'F') return c - 'A' + 10;
  if (c >= 'a' && c <= 'f') return c - 'a' + 10;
  return -1;
}

// type + (arg!=0 ? arg : none) 프레임 전송
void sendFrame(char type, char arg) {
  uint8_t ck = (uint8_t)type;
  link.print('<');
  link.print(type);
  if (arg) { ck ^= (uint8_t)arg; link.print(arg); }
  link.print('*');
  link.print((char)hexNibble((ck >> 4) & 0x0F));
  link.print((char)hexNibble(ck & 0x0F));
  link.print('>');
  link.print('\n');
}

// 비차단 파서: 유효 프레임 수신 시 true + payload(최대 2자: type[,arg]) 반환
bool pollFrame(char* outType, char* outArg) {
  while (link.available()) {
    char c = link.read();
    if (c == '<') { inFrame = true; rxlen = 0; continue; }
    if (!inFrame) continue;
    if (c == '>' || c == '\n') {
      inFrame = false;
      // rxbuf: TYPE [ARG] '*' H H
      if (rxlen >= 3) {
        int star = -1;
        for (uint8_t i = 0; i < rxlen; i++) if (rxbuf[i] == '*') { star = i; break; }
        if (star >= 1 && star == rxlen - 3) {
          uint8_t ck = 0;
          for (int i = 0; i < star; i++) ck ^= (uint8_t)rxbuf[i];
          int8_t hi = unhex(rxbuf[star + 1]), lo = unhex(rxbuf[star + 2]);
          if (hi >= 0 && lo >= 0 && ck == (uint8_t)((hi << 4) | lo)) {
            *outType = rxbuf[0];
            *outArg  = (star >= 2) ? rxbuf[1] : 0;
            return true;
          }
        }
      }
      rxlen = 0;
      continue;
    }
    if (rxlen < sizeof(rxbuf) - 1) rxbuf[rxlen++] = c;
    else { inFrame = false; rxlen = 0; }   // 오버플로 → 리셋
  }
  return false;
}

void ledColor(uint8_t r, uint8_t g, uint8_t b) {
  for (uint16_t i = 0; i < LED_COUNT; i++) strip.setPixelColor(i, strip.Color(r, g, b));
  strip.show();   // <-- 인터럽트 정지 구간. SoftSerial 수신과의 충돌 스트레스 지점.
}

void ledForType(char t) {
  switch (t) {
    case 'A': ledColor(60, 45, 0); break;   // 노랑
    case 'B': ledColor(35, 0, 50); break;   // 보라
    case 'C': ledColor(0, 55, 0); break;    // 초록
    case 'P': ledColor(0, 0, 50); break;    // 핑=파랑
    default:  ledColor(8, 8, 8);  break;
  }
}

// ====================================================================
void setup() {
  Serial.begin(115200);
  link.begin(LINK_BAUD);
  strip.begin();
  strip.setBrightness(LED_BRIGHT);
  ledColor(8, 8, 8);
  delay(200);
#ifdef LINK_SENDER
  Serial.println(F("=== M6 link :: SENDER ==="));
#else
  Serial.println(F("=== M6 link :: RECEIVER ==="));
#endif
}

// ---------------- 통계 ----------------
unsigned long lastStat = 0;
const unsigned long STAT_MS = 3000;

#ifdef LINK_SENDER
const char SEQ[] = {'A', 'B', 'C', 'P'};
uint8_t seqIdx = 0;
unsigned long lastSend = 0;
const unsigned long ACK_TIMEOUT = 300;
const uint8_t MAX_RETRY = 3;
unsigned long nSent = 0, nAcked = 0, nRejected = 0, nRetry = 0, nFailed = 0;

void loop() {
  unsigned long now = millis();

  // NeoPixel 를 계속 갱신(스트레스). 송신 사이에도 show() 빈번 호출.
  static unsigned long lastLed = 0;
  if (now - lastLed >= LED_MS) { lastLed = now; ledForType(SEQ[seqIdx]); }

  if (now - lastSend >= SEND_MS) {
    lastSend = now;
    char type = SEQ[seqIdx];
    seqIdx = (seqIdx + 1) % sizeof(SEQ);

    bool done = false;
    for (uint8_t attempt = 0; attempt <= MAX_RETRY && !done; attempt++) {
      if (attempt > 0) nRetry++;
      sendFrame(type, 0);
      nSent++;
      unsigned long t0 = millis();
      while (millis() - t0 < ACK_TIMEOUT) {
        char rt, ra;
        if (pollFrame(&rt, &ra)) {
          if (rt == 'K' && ra == type) { nAcked++; done = true; break; }
          if (rt == 'R' && ra == type) { nRejected++; done = true; break; }
        }
      }
    }
    if (!done) nFailed++;
  }

  if (now - lastStat >= STAT_MS) {
    lastStat = now;
    Serial.print(F("[SENDER] sent=")); Serial.print(nSent);
    Serial.print(F(" acked=")); Serial.print(nAcked);
    Serial.print(F(" rejected=")); Serial.print(nRejected);
    Serial.print(F(" retry=")); Serial.print(nRetry);
    Serial.print(F(" FAILED=")); Serial.println(nFailed);
  }
}

#else  // RECEIVER

unsigned long nRecv = 0, nAckSent = 0;
char lastType = '?';

void loop() {
  unsigned long now = millis();

  // NeoPixel 스트레스: 주기적 show()
  static unsigned long lastLed = 0;
  if (now - lastLed >= LED_MS) { lastLed = now; ledForType(lastType); }

  char t, a;
  if (pollFrame(&t, &a)) {
    nRecv++;
    lastType = t;
    // 수신 명령 ACK: K + 원래 type 에코
    sendFrame('K', t);
    nAckSent++;
  }

  if (now - lastStat >= STAT_MS) {
    lastStat = now;
    Serial.print(F("[RECEIVER] recv=")); Serial.print(nRecv);
    Serial.print(F(" ackSent=")); Serial.print(nAckSent);
    Serial.print(F(" last=")); Serial.println(lastType);
  }
}
#endif
