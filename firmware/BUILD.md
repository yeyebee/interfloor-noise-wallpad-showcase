# 빌드 / 업로드 절차

보드: Arduino Uno 2개. 포트는 환경마다 다르니 `arduino-cli board list`로 확인.
**현재 버전은 `firmware/v2/{upper,lower}`** (v1 `firmware/{upper,lower}` 및 `modules/` 는 개발 이력).

## ⚠️ 반드시 vendored 패치 라이브러리로 빌드

`firmware/vendor/DFRobot_LcdDisplay` 는 LCD 페이징 속도를 위해 패치한 사본이다
(writeCommand 의 청크당 `delay(50)` → `delay(5)`). 글로벌 설치본(느림)이 아니라
**이 사본을 쓰도록 `--library` 플래그를 반드시 붙인다.** 안 붙이면 조용히 느린
원본이 컴파일됨. (아래 명령은 저장소 루트에서 실행 — 상대경로)

```sh
LIB="firmware/vendor/DFRobot_LcdDisplay"

# 위층 (포트는 본인 환경값으로)
arduino-cli compile --upload -p <UPPER_PORT> --fqbn arduino:avr:uno --library "$LIB" firmware/v2/upper
# 아래층
arduino-cli compile --upload -p <LOWER_PORT> --fqbn arduino:avr:uno --library "$LIB" firmware/v2/lower
```

> Arduino IDE 로 빌드하려면 각 스케치 폴더의 `src/` 에 라이브러리를 번들해야 한다
> (IDE 는 `--library` 미지원). 자세한 건 README 의 "빌드" 참고.

- `compile --upload` 를 쓸 것. `upload` 단독은 재컴파일을 안 해 **소스 수정이 반영 안 됨**.
- 컴파일 로그에 `사용됨: ...firmware/vendor/DFRobot_LcdDisplay` 가 떠야 패치본이 적용된 것.

## 의존 라이브러리
- DFRobot_LcdDisplay (vendored, 패치됨)
- Adafruit NeoPixel (글로벌 설치본 사용 OK)
- SoftwareSerial, Wire (코어 내장)

## 모듈 테스트 스케치
`firmware/modules/*` 는 부품별 독립 테스트(M1~M6). i2c_scan 은 LCD 배선 진단용.

## 포트 점유 주의
Arduino IDE 시리얼 모니터가 열려 있으면 업로드가 "Access denied" 로 실패한다.
모니터를 닫고 업로드할 것.
