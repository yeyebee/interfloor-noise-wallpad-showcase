# 층간소음 소통 월패드 (Arduino 데모)

위층 / 아래층 두 세대를 각각 **Arduino Uno** 보드 1개로 구성한 층간소음 **소통** 월패드.
아래층 거주자가 버튼으로 위층에 정중한 메시지를 보내고, 위층은 피에조로 자기 진동(소음)을
감지한다. 핵심 아이디어는 **무고 방지** — 위층이 실제로 시끄러운 상태일 때만 아래층의
"알림/요청"이 전달되고, 서로의 상호작용(알림→감사→확인)이 체인으로 이어진다.

> 두 보드는 50cm 근거리 **UART**로 통신한다. 프레임 + 체크섬 + ACK/재전송으로 무손실을
> 목표로 하고, 이벤트 카운트는 양쪽이 **max 동기화**해 한쪽만 재부팅돼도 값이 유지된다.

```
   ┌──────────────────────┐      UART (D10/D11, 교차)      ┌──────────────────────┐
   │   아래층 보드 (Uno)    │  <─────────────────────────>  │    위층 보드 (Uno)     │
   │  · 버튼 A/B/C (D4/5/6) │   프레임+체크섬+ACK/재전송      │  · 피에조 진동센서 (A0) │
   │  · NeoPixel 18 (D7)   │   + 카운트 max 동기화           │  · NeoPixel 18 (D7)   │
   │  · DFR0997 LCD (I2C)  │                               │  · DFR0997 LCD (I2C)   │
   │   "소음지수 데코 화면"  │                               │  · 감사확인 버튼 (D6)   │
   └──────────────────────┘                               └──────────────────────┘
          송신자                                              수신자 + 진동 감지
```

## 동작 (v2)

위층은 자기 진동을 **level(0~100)** 로 환산하고 **임계치 50** 하나로 2구간(조용함 / 시끄러움)을
나눈다. 아래층 버튼은 이 상태에 따라 판정된다.

| 상황 | 버튼 | 결과 | 카운트 |
|------|------|------|--------|
| 위층 **시끄러움** | A 알림 | 위층 노랑 + "조금만 조심해 주세요" | 알림 +1 |
| 위층 **시끄러움** | B 요청 | 위층 보라 + "잠시만 함께 배려해 주세요" | 요청 +1 |
| 위층 **조용함** | A / B | 아래층 "현재 소음 없음" (전송 안 됨) | — |
| **직전 알림/요청 수락 이력 있음** | C 감사 | 위층 초록 + "배려해 주셔서 감사합니다" | 감사 +1 |
| 이력 없음 | C 감사 | 아래층 "먼저 요청해주세요" | — |

**확인 채널** — 위층이 감사를 받은 뒤 **위층 감사버튼(D6) 더블클릭** → 아래층에 "확인하였습니다"
+ 네오픽셀 초록. (감사 받은 적 없으면 무반응)

**카운트 동기화** — 알림/요청/감사 수락 횟수를 양쪽 LCD에 표시. 이벤트마다 서로의 값을
교환해 `max` 로 맞춘 뒤 증가시켜, 한쪽만 재부팅해도 값이 복원된다.

## 저장소 구조

```
firmware/
  v2/{upper,lower}/     ← 현재 버전 (이 문서 기준)
  {upper,lower}/        ← v1 (개발 이력)
  modules/              ← 부품별 독립 테스트 스케치 (M1~M6, i2c_scan, fonttest)
  common/board_config.h ← 확정 핀맵/상수
  vendor/DFRobot_LcdDisplay/  ← DFRobot LCD 라이브러리 (속도 패치본, MIT)
  BUILD.md
docs/                   ← 설계 문서 (01~06: 초기 설계, v2-설계.md: 최종)
```

## 빌드 / 업로드

보드: Arduino Uno ×2. 자세한 절차는 [firmware/BUILD.md](firmware/BUILD.md).

**arduino-cli** (저장소 루트에서):
```sh
LIB="firmware/vendor/DFRobot_LcdDisplay"
arduino-cli compile --upload -p <UPPER_PORT> --fqbn arduino:avr:uno --library "$LIB" firmware/v2/upper
arduino-cli compile --upload -p <LOWER_PORT> --fqbn arduino:avr:uno --library "$LIB" firmware/v2/lower
```

- **패치 라이브러리 필수**: `firmware/vendor/DFRobot_LcdDisplay` 는 `writeCommand` 의 청크당
  `delay(50)→delay(5)` 로 고친 사본이다. `--library` 로 이걸 써야 LCD 전환이 빠르다.
- **Adafruit NeoPixel** 은 Arduino Library Manager 에서 설치.
- Arduino IDE 로 빌드하려면 각 스케치의 `src/` 에 라이브러리를 번들해야 한다(IDE 는 `--library` 미지원).

## 하드웨어

- **LCD**: DFRobot DFR0997 (Gravity 2.0" IPS 컬러, ESP32-S3, I2C 주소 0x2C, 한글 지원)
- **LED**: WS2812/NeoPixel 18픽셀 (D7)
- **버튼**: active-low, `INPUT_PULLUP` (아래층 D4/D5/D6, 위층 확인용 D6)
- **진동**: 피에조 압전소자 → 위층 A0 (아래층은 미연결, LCD는 데코)
- **링크**: SoftwareSerial D10(RX)/D11(TX), 9600, 교차 배선 + 공통 GND

핀맵/BOM/전기 주의사항은 [docs/02-하드웨어.md](docs/02-하드웨어.md).

## 문서

| 문서 | 내용 |
|------|------|
| [docs/v2-설계.md](docs/v2-설계.md) | **v2 최종 설계** (2구간·버튼매트릭스·카운트동기화·확인채널·프로토콜) |
| [docs/01-요구사항.md](docs/01-요구사항.md) ~ [06](docs/06-모듈테스트계획.md) | 초기 설계·하드웨어·프로토콜·상태머신·모듈테스트 |

## 개발 여정에서 다룬 것들 (엔지니어링 하이라이트)

- **NeoPixel `show()` ↔ SoftwareSerial 충돌** — `show()` 가 인터럽트를 끄는 동안 RX 바이트가
  깨진다. 3단계 부하 테스트로 특성화하고, "LED는 변화 시에만 갱신 + ACK/재전송 + LCD 중 링크
  수신 차단" 으로 해결. ([docs/06](docs/06-모듈테스트계획.md))
- **DFR0997 LCD 라이브러리 병목** — 명령마다 `delay(50)` 이 걸려 페이징이 느렸다. 라이브러리를
  vendoring 해서 `delay(5)` 로 패치.
- **소음 지수 필터** — 이동평균이 강타 사이 0값에 끌려 내려가는 문제 → **슬루율 제한(빠른 상승,
  느린 하강)** 으로 교체. 게이지와 상태 구간을 같은 `level` 하나에서 도출해 일치시킴.
- **LCD 전환 최적화** — 페이지 전환마다 `cleanScreen` + 위젯 재생성 → 위젯을 부팅 시 1회만 만들고,
  **투명/불투명 토글 "덮개" 사각형**으로 오버레이해 재생성·잔상 없이 즉시 전환.
- **견고성** — `Wire.setWireTimeout` + 워치독(4초)으로 I2C 정지/행 자동 복구.

## 라이선스 / 서드파티

- 본 프로젝트 코드: **MIT** ([LICENSE](LICENSE)).
- `firmware/vendor/DFRobot_LcdDisplay`: DFRobot 의 **MIT** 라이선스 라이브러리를 속도 패치한 사본
  (원 저작권/라이선스 표기는 소스 헤더에 보존, 변경점 주석 표기).
- Adafruit NeoPixel (LGPL-3.0)은 번들하지 않음 — Library Manager 로 설치.

> 이 저장소는 학습/포트폴리오용 공개 스냅샷이다. 실제 동작에는 위 하드웨어와 라이브러리 설치가 필요하다.
