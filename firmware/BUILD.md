# Uno 두 대에 월패드 올리기

[위층](v2/upper/upper.ino)과 [아래층](v2/lower/lower.ino)은 별개 프로그램이다. 폴더 이름에 `v2`가 있는지 먼저 확인한다. [부품과 배선](../docs/v2-설계.md) · [결선·동작 카드](../docs/card.html)

## 빌드 환경

아래는 이 저장소의 소스를 컴파일한 조합이다. Arduino CLI가 설치돼 있고 현재 폴더가 저장소 루트라고 가정한다. 이미 해당 버전이 설치돼 있으면 설치 명령은 건너뛴다.

```sh
arduino-cli version
arduino-cli core update-index
arduino-cli core install arduino:avr@1.8.6
arduino-cli lib install "Adafruit NeoPixel@1.15.5"
```

SoftwareSerial과 Wire는 AVR 코어에 들어 있다. LCD는 저장소의 [DFRobot_LcdDisplay 2.0.0](vendor/DFRobot_LcdDisplay)을 쓴다. I²C 쓰기 명령에서 청크마다 기다리는 시간을 50ms에서 5ms로 줄인 버전이다. 따로 설치한 라이브러리와 이름이 같으므로 아래의 `--library`를 두 보드 모두에 지정한다.

## 먼저 업로드 없이 빌드

```sh
arduino-cli compile --fqbn arduino:avr:uno --library firmware/vendor/DFRobot_LcdDisplay firmware/v2/upper
arduino-cli compile --fqbn arduino:avr:uno --library firmware/vendor/DFRobot_LcdDisplay firmware/v2/lower
```

2026년 12월 17일에 Arduino CLI 1.2.0으로 확인한 값이다. `--verbose`를 더하면 사용된 LCD 라이브러리의 실제 경로를 볼 수 있다.

| 스케치 | 플래시 사용량 / 32,256 B | 전역 변수 / 2,048 B |
| --- | ---: | ---: |
| 위층 | 15,826 B | 957 B |
| 아래층 | 15,086 B | 905 B |

전역 변수 수치에는 실행 중에 쓰는 스택이나 동적 할당이 포함되지 않는다. 이번 확인은 컴파일까지 했다. 실물 실험 기록은 [모듈별 결과](../docs/06-모듈테스트계획.md)에서 볼 수 있다.

## 보드에 올리기

1. USB에 한 대씩 연결하고 `arduino-cli board list`로 나타나는 포트 이름을 적어 둔다. 시리얼 모니터를 닫는다.
2. 아래의 `COM11`과 `COM43`을 각각 확인한 위층·아래층 포트로 바꾼다. 컴파일과 업로드를 한 번에 진행한다.
3. 부팅할 때 위층 피에조를 건드리지 않는다. 처음 읽는 200개 값이 기준이 된다.

```sh
arduino-cli compile --upload -p COM11 --fqbn arduino:avr:uno --library firmware/vendor/DFRobot_LcdDisplay firmware/v2/upper
arduino-cli compile --upload -p COM43 --fqbn arduino:avr:uno --library firmware/vendor/DFRobot_LcdDisplay firmware/v2/lower
```

Arduino IDE에서 직접 열 때는 Adafruit NeoPixel을 설치한 뒤 각 스케치 폴더로 `vendor/DFRobot_LcdDisplay/src`의 소스와 헤더를 복사해 함께 빌드한다. 예를 들어 `upper.ino` 옆에 `DFRobot_LcdDisplay.cpp`와 `DFRobot_LcdDisplay.h`를 둔다. 두 파일의 상대 위치를 같게 유지한다. 보드 선택은 두 대 모두 Arduino Uno다.

## 업로드 후 확인 순서

| 순서 | 입력 | 예상하는 결과 |
| --- | --- | --- |
| 1 | 부팅 직후 아래층 C | 아래층에 ‘먼저 요청해주세요’ |
| 2 | 조용할 때 아래층 B | ‘현재 소음 없음’, 횟수 그대로 |
| 3 | 위층 센서에 연달아 진동을 주고 빨간불이 켜진 동안 B | 위층 보라색, 요청 수락. 표시가 돌아오면 양쪽에 요청 1 |
| 4 | 진동이 가라앉은 뒤 C | 위층 초록색과 감사 문구 |
| 5 | 위층 D6를 400ms 안에 두 번 누름 | 아래층 초록색과 ‘확인하였습니다.’ |
| 6 | 다시 C | 추가 요청을 하지 않았으므로 보류 |

## 한 부분이 동작하지 않을 때

- **화면이 비어 있다면** [i2c_scan](modules/i2c_scan)으로 `0x2C` 응답을 보고 [m2_lcd](modules/m2_lcd)와 [m_fonttest](modules/m_fonttest)로 한글과 게이지를 확인한다. 패널의 I²C 스위치, A4와 A5도 확인한다.
- **버튼이나 지수가 움직이지 않으면** [m1_button](modules/m1_button)으로 LOW 입력을, [m4_piezo](modules/m4_piezo)로 위층 A0의 변화를 확인한다. 아래층 지수는 0으로 고정돼 있다.
- **불빛이나 통신을 따로 시험하려면** [m3_neopixel](modules/m3_neopixel)과 [m6_link](modules/m6_link)를 쓴다. 이 두 시험은 12픽셀 설정이다. M6는 한 대를 기본 수신기로, 다른 한 대를 송신기로 빌드한다. TX와 상대 RX를 교차하고 GND도 연결한다.
- 모듈 시험을 끝내면 양쪽에 v2를 다시 올린다. v1 및 모듈용 메시지와 v2 프레임은 호환되지 않는다.

```sh
arduino-cli compile --fqbn arduino:avr:uno firmware/modules/m6_link
arduino-cli compile --fqbn arduino:avr:uno --build-property "compiler.cpp.extra_flags=-DLINK_SENDER" firmware/modules/m6_link
```
