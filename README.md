# 층간소음 소통 월패드

아래층에서 **알림**이나 **요청** 버튼을 누르면 위층의 Arduino Uno가 바닥의 진동을 확인한다. 진동 지수가 50 이상일 때만 위층에 부탁을 띄운다. 조용해진 뒤에는 아래층이 **감사**를 보내고, 위층이 초록 버튼을 두 번 눌러 **확인**을 돌려준다.

**[작동만 보기 · YouTube Shorts](https://youtube.com/shorts/C4FGeNkEKrE?feature=share)** · **[제작 과정과 작동 영상 전체 보기](https://youtu.be/FMZiELob7xY)**

[제작기 읽기](blog-post.md) · [시뮬레이터](docs/card.html) · [사진과 영상 시간표](docs/photos/README.md) · [배선](docs/v2-설계.md) · [펌웨어 빌드](firmware/BUILD.md)

| 두 층 모형 | 위층에 요청 | 위층에 감사 | 아래층에 확인 |
| :---: | :---: | :---: | :---: |
| [![버튼 세 개와 LCD가 각 층에 달린 두 층 모형](docs/photos/wallpad.jpg)](docs/photos/wallpad.jpg) | [![요청이 도착해 위층이 보라색으로 빛난다](docs/photos/request.jpg)](docs/photos/request.jpg) | [![감사 인사를 받아 위층에 초록불이 켜졌다](docs/photos/thanks.jpg)](docs/photos/thanks.jpg) | [![위층이 답해 아래층에 초록불이 켜졌다](docs/photos/confirmed.jpg)](docs/photos/confirmed.jpg) |

*6월 26일에 촬영한 [두 층 모형 시연(05:56)](https://youtu.be/FMZiELob7xY?t=356). 아래층에서 [감사를 보내면(06:39)](https://youtu.be/FMZiELob7xY?t=399) 위층에 초록불이 켜지고, 위층에서 [확인을 보내면(06:48)](https://youtu.be/FMZiELob7xY?t=408) 아래층에 초록불이 켜진다.*

이 프로젝트는 두 세대의 의사소통을 실험하는 탁상 모형이다. LCD의 ‘소음 지수’는 위층 피에조의 변화량을 0~100으로 환산한 값이다. 실제 음압(dB)이나 소음 발생 세대를 판정할 수 없다.

## 보드 없이 먼저 해 보기

[**docs/card.html**](docs/card.html)을 한 파일로 내려받아 브라우저에서 연다. GitHub에서 코드가 보이면 파일 화면 오른쪽 위의 **Download raw file**을 사용한다. 별도 서버나 설치가 필요 없다.

[![지수가 50인 위층에 보라색 요청이 도착하고 아래층에 전달 결과가 표시된 시뮬레이터](docs/card-sim.png)](docs/card.html)

- **시연 재생**으로 지수 49에서 보류된 요청이 50에서 전달되는 순간과, 지수가 0으로 돌아온 뒤의 감사·확인을 볼 수 있다.
- **두드리기**로 짧은 진동을 주거나 지수를 직접 고정한다. 왼쪽 월패드의 동그란 버튼도 누를 수 있다.
- **두 보드의 기록**에서 첫 응답 유실이나 연결 끊김을 선택해 재전송을 관찰한다. 한 층을 재시작하고 같은 버튼을 다시 눌러 두 층의 횟수를 비교할 수 있다.
- **핀 결선** 탭에는 두 Uno 사이의 송수신 방향과 상태별 문구가 있다. [그림만 보기](docs/card-wiring.png)

## 실물로 만들기

각 층에 **Arduino Uno 1대, DFRobot DFR0997 LCD 1대, WS2812 LED 18개**를 쓴다. 센서는 위층 한 곳에 연결한다. 아래층에는 버튼 3개, 위층에는 확인 버튼 1개가 필요하다. 사진 속 위층의 왼쪽 버튼 두 개는 외관용이다.

| 연결 | 위층 | 아래층 |
| --- | --- | --- |
| 피에조 모듈 아날로그 출력 | A0 | 없음. 게이지 0 고정 |
| 버튼 · 누르면 LOW | D6 확인 | D4 알림, D5 요청, D6 감사 |
| LCD · I²C `0x2C` | A4 SDA, A5 SCL | A4 SDA, A5 SCL |
| NeoPixel DIN | D7 | D7 |
| SoftwareSerial · 9600bps | D11 TX → 아래층 D10 RX | D11 TX → 위층 D10 RX |

두 보드의 GND를 서로 연결한다. 약 50cm의 근거리 배선으로 시험했다. 배선하기 전에 [v2 부품과 핀맵](docs/v2-설계.md)과 [LCD 뒷면의 모드 선택 스위치](docs/photos/20260622_180147.jpg)를 확인한다.

현재 버전은 [위층 스케치](firmware/v2/upper/upper.ino)와 [아래층 스케치](firmware/v2/lower/lower.ino) 한 쌍이다. Arduino CLI에 AVR 코어와 Adafruit NeoPixel을 설치한 뒤 저장소 루트에서 다음을 실행한다.

```sh
arduino-cli compile --fqbn arduino:avr:uno --library firmware/vendor/DFRobot_LcdDisplay firmware/v2/upper
arduino-cli compile --fqbn arduino:avr:uno --library firmware/vendor/DFRobot_LcdDisplay firmware/v2/lower
```

포함된 LCD 라이브러리는 쓰기 명령의 청크당 대기 시간을 50ms에서 5ms로 줄였다. `--library`로 이 사본을 지정한다. [설치, 포트 선택, 업로드와 실물 점검 순서](firmware/BUILD.md)

## 버튼을 눌렀을 때

| 입력 | 받는 조건 | 상대편 표시 |
| --- | --- | --- |
| 아래층 A · 알림 | 위층 지수 ≥ 50 | 위층 노랑 · 조금만 조심해 주세요 |
| 아래층 B · 요청 | 위층 지수 ≥ 50 | 위층 보라 · 잠시만 함께 배려해 주세요 |
| 아래층 C · 감사 | 이전에 수락한 알림·요청에 아직 감사하지 않음 | 위층 초록 · 배려해 주셔서 감사합니다. |
| 위층 D6 · 확인 | 감사를 받은 뒤 400ms 안에 두 번 누름 | 아래층 초록 · 확인하였습니다. |

지수가 낮아 A·B를 거절하면 아래층에 ‘현재 소음 없음’, 감사할 요청이 없으면 ‘먼저 요청해주세요’가 뜬다. 전송 자체에 실패하면 ‘통신 오류’가 뜬다. 위층은 메시지 표시 동안 해당 색을 약 4초간 유지한다. 평소에는 지수가 50 이상일 때만 빨간불이 켜진다.

## 구현과 검증

| 궁금한 점 | 확인할 곳 |
| --- | --- |
| 강한 입력 한 번으로 지수가 100까지 오를까? | [제작기](blog-post.md)에서 30ms 단위로 계산한 상승·감쇠 예시 |
| 답이 없을 때 같은 요청을 두 번 세지 않으려면? | [v2 프레임과 중복 처리](docs/v2-설계.md)에 XOR, 순번, 300ms 대기와 최대 3회 재전송 규칙 |
| LED를 매번 갱신해도 될까? | [M6 통신 시험](firmware/modules/m6_link/m6_link.ino)에 12픽셀 부하 시험 기록. v2는 색이 달라질 때만 갱신 |
| 한 보드만 재시작하면? | [v2 재시작 동작](docs/v2-설계.md). 다음 교환에서 각 횟수의 최댓값을 복구한다. 위층의 감사·확인 가능 여부는 복구되지 않는다 |
| LCD가 멈추면? | 두 스케치가 I²C 타임아웃 25ms와 4초 워치독을 설정한다. [부품별 진단](firmware/BUILD.md) |

시뮬레이터의 규칙은 Node.js 22 이상에서 `node --test tests/wallpad.test.mjs`로 확인할 수 있다. 이 시험은 HTML 안의 모델을 읽어 실행하고 v2 스케치의 상수와 문구를 대조한다. 실제 배선과 보드의 동시 송수신은 실물에서 따로 확인한다.

## 소스와 개발 기록

- [firmware/v2](firmware/v2)에는 현재 사용하는 두 스케치가 있다. 설정은 각 파일의 상단에 있다.
- [firmware/modules](firmware/modules)에는 I²C 스캔, 버튼, LCD, 글꼴, NeoPixel, 피에조, UART의 독립 시험 7개가 있다.
- [초기 위층 코드](firmware/upper/upper.ino), [초기 아래층 코드](firmware/lower/lower.ino), [공통 설정 기록](firmware/common/board_config.h)은 개발 이력이다.
- 초기 문서에는 [요구사항](docs/01-요구사항.md), [하드웨어](docs/02-하드웨어.md), [통신](docs/03-통신프로토콜.md), [상태 전이](docs/04-로직-상태머신.md), [검토 질문](docs/05-미해결질문.md), [부품 시험](docs/06-모듈테스트계획.md)이 있다. 제작에는 [v2 설계](docs/v2-설계.md)를 기준으로 한다.

프로젝트 코드는 [MIT](LICENSE)로 제공한다. [DFRobot_LcdDisplay](firmware/vendor/DFRobot_LcdDisplay)는 MIT 라이선스의 수정본으로 원 저작자 표시와 변경 주석을 유지했다. Adafruit NeoPixel은 별도 설치한다.
