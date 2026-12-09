# X3 MQTT Mock UI

GUI **0.6** · mTLS 기본 연결 · [도어 USB–UART Rev D](docs/NT1-MOCON-Door-USB-UART-Rev-D.pdf) · [버전 기록](sw_version.md)

맥북 GUI와 Windows의 Ubuntu 가상차량을 업체 브로커 또는 맥북 시험 브로커에 연결하는 절차와 합격 기준은 [두 장비 운영 매뉴얼](docs/X3-Mac-WSL-Operations-Manual.md)에 있습니다.

손님 앱, 관리자 FMS, 차량 현장 버튼이 한 적재함 문을 어떻게 공유하는지 확인하는 브라우저 GUI입니다. 시험 대상은 차량 `sim-01`의 1번 문과 주문 `demo-order-1`입니다.

## 단독 실행

macOS 또는 Ubuntu에서 저장소 루트의 명령을 실행합니다. Bash와 C++17 컴파일러가 필요합니다. macOS에서는 Xcode Command Line Tools, Ubuntu에서는 `g++`를 사용할 수 있습니다. 빌드에는 저장소에 포함된 JsonCpp를 사용합니다.

```bash
bash src/gui.sh local
```

터미널의 `GUI_READY` 다음에 표시되는 주소를 엽니다. 손님 앱에서 **잠금 해제**를 누르면 현장 버튼을 사용할 권한이 생깁니다. 물리 락 상태는 별도 피드백으로 표시됩니다. 현장 버튼을 한 번 누르면 열리고, 완전히 열린 뒤 다시 누르면 닫힙니다. 차량 그림의 측면 도어와 조작 이력에서 이 과정을 확인할 수 있습니다.

### 화면 사용

- **운영 데스크**가 기본 화면입니다. 왼쪽 적재함 카드에서 문 위치·래치·락을 확인하고, **원격 열기 요청** 또는 **원격 닫기 요청**을 누른 뒤 차량과 도어를 확인해 전송합니다. 요청을 접수하면 접수 결과가 먼저 표시되고, 도어 그림은 Edge가 회신한 위치 상태에 따라 바뀝니다. N3 측면 도어가 위로 올라가는 모습은 동작을 설명하기 위한 예시입니다. 고장이나 위치 미확인은 빗금으로 표시합니다.
- **신호 진단**은 읽기 전용 화면입니다. 속도·기어·EPB, 정차 판정, DCU 연결, 마지막 상태 보고 시각과 FMS 수신 후 경과 시간을 표시합니다. 수신 그래프의 한 칸은 1초이며, 해당 초에 FMS가 Edge 상태 보고를 한 번 이상 받으면 색이 채워집니다. 이 값들은 로컬 또는 MQTT 시험 Edge의 모의 섀시 값입니다. 실차 CAN 프레임별 주기·만료 정보는 현재 MQTT 상태 보고에 포함되지 않습니다.
- **도어 동작 시험**에서 손님·관리자·현장 버튼 5개를 직접 누르고 시험 조건 13개를 편집할 수 있습니다. 상단의 **시험 조건 ↓**로 입력 표에 바로 이동합니다. 입력 중 탭을 바꿔도 같은 세션에서 편집과 상태 조회가 계속됩니다.

## 아키텍처

MQTT 모드에서 맥북 GUI는 브로커를 통해 오린 Edge와 통신합니다. Edge와 도어 제어기 사이는 USB 시리얼이며, 별도 모의 DCU에서 차량 옆 버튼과 센서 피드백을 재현할 수 있습니다. [USB 시리얼 시험 방법](docs/X3-Mac-WSL-Operations-Manual.md#usb-시리얼로-도어-시험하기)

- **브라우저와 HTTP 서버** — `src/gui_main.cpp`의 C++17 서버가 루프백 주소에서 화면과 로컬 정적 자산을 제공합니다. `src/render.cpp`는 같은 Edge 스냅샷으로 운영·진단 화면을 구성하고, `src/web/scenario.js`는 `/scenario/state` 응답으로 두 화면의 표시값을 갱신합니다. 입력과 원격 조작은 각각 기존 `/scenario/edit`와 `/action`을 사용합니다. HTTP 포트는 자동 배정하며 `NT1_GUI_PORT`로 고정할 수 있습니다.
- **GUI와 FMS** — `src/engine.cpp`의 작업 스레드가 조작과 상태 조회를 처리합니다. `src/fms.cpp`는 조작을 권한 요청, 도어 명령 또는 모의 입력으로 변환하고 같은 `requestId`의 응답을 확인합니다.
- **로컬 모드** — 한 프로세스 안에서 FMS가 `src/door.cpp`의 Edge와 모의 도어 제어기(DCU)를 호출합니다. 개발자 한 명이 브로커 없이 전체 화면 동작을 재현할 수 있습니다.
- **MQTT 모드** — GUI/FMS의 `src/mqtt.cpp`가 Mosquitto CLI로 브로커에 연결합니다. 별도의 게이트웨이에서 실행하는 Ubuntu Edge가 명령을 판단하고 모의 DCU 피드백을 반환합니다. GUI는 정상 연결에서 약 1초마다 `REQUEST_STATUS`를 전송합니다. 명령 ACK는 접수를 뜻하며, 열림·닫힘 표시는 Edge가 회신한 상태를 따릅니다.

### 두 장비 연결

[운영 매뉴얼](docs/X3-Mac-WSL-Operations-Manual.md) 2절에 따라 맥북에 브로커·GUI 인증서를 설치하고 Ubuntu에 차량 인증서를 설치합니다. 다음은 맥북 LAN 주소가 서버 인증서에 `IP:192.168.10.20`으로 등록된 경우입니다.

```bash
env -u MQTT_HOST NT1_BIND_IP=192.168.10.20 bash src/gui.sh mqtt
```

Ubuntu 게이트웨이 루트에서 `MQTT_HOST=192.168.10.20 bash src/ubuntu.sh`를 실행하고 브라우저에서 **Edge 연결**을 확인합니다. 기본 포트는 8883입니다. 기존 브로커에는 양쪽에 인증서와 일치하는 `MQTT_HOST`를 지정합니다. [상황별 MQTT 메시지 예시](docs/MQTT-Output.txt)

### 시험 조건과 피드백

- 운영 데스크의 **차량 시험 조건** 표에서 13개 조건을 편집합니다. 드롭다운 8개는 선택 즉시, 숫자 5개는 마지막 입력 약 0.3초 뒤에 전송합니다. **Edge 적용값** 열은 Edge가 회신한 값입니다.
- **개방**에는 P단, 정차, E-Stop 해제, EPB 체결, 스로틀 0%, 종방향 가속도 −0.2~+0.2 m/s²(양 끝 포함), 유효한 섀시 신호, 정상 DCU, 장애물·도어 고장 없음이 필요합니다. 손님은 버튼 권한을 먼저 요청하고 관리자는 원격 개방을 요청할 수 있습니다.
- **닫기**에는 정차, 유효한 섀시 신호, E-Stop 해제, 정상 DCU, 장애물·도어 고장 없음이 필요합니다. 모의 도어는 이동 중 조건이 깨지면 중간 정지하고, 원인을 해소한 뒤 닫기 요청으로 복구합니다.
- **고정 판정**은 정상 DCU, 닫힘 위치, 고장·장애물 없음, 래치 또는 락의 ON 피드백을 요구합니다. 래치와 락에 적용한 OR 조건은 벤치용 가정입니다. 주행 모드·배터리·브레이크·방향지시등은 관찰값입니다.
- 기본값에서 손님 권한을 받은 뒤 기어를 D로 바꾸면 권한이 해제됩니다. P로 복구한 후 현장 버튼을 눌러 새 권한이 필요한지 확인할 수 있습니다.

## 프로토콜과 배포 파일

업무 토픽은 `nt1/lab-full/sim-01/` 아래의 `door/arm`, `door/cmd`, `door/ack`, `door/event`, `door/status`, `sys/status`입니다. 모의 조건 변경은 `nt1-sim/lab-full/sim-01/input`과 같은 경로의 `ack`를 사용합니다. 프로토콜 원문은 서버와 차량 간 도어·차량 상태 인터페이스를 기술합니다. [프로토콜 ICD rev 0.2, 34쪽](docs/NT1-Edge-MQTT-ICD-Door-Control-and-Vehicle-Status-rev0.2-draft.pdf)

`src/`에 C++ 소스, `src/web/`에 브라우저 자산, `lib/jsoncpp/`에 JsonCpp 1.9.5 소스와 라이선스, `src/tests/`에 HTTP·프로세스 회귀 검사가 있습니다. MQTT 연결에는 외부 명령 `mosquitto_pub`과 `mosquitto_sub`가 필요합니다. [JsonCpp 라이선스](lib/jsoncpp/LICENSE) · [소프트웨어 버전과 검증 범위](sw_version.md)

## 회귀 검사

Ubuntu/WSL에서 Python 3와 C++17 컴파일러로 실행합니다. 첫 명령은 이 저장소만 사용합니다. 두 번째 명령은 게이트웨이도 빌드해 독립 프로세스 간 통신, 현장 버튼, 주기적 상태 조회, Edge 중단 처리를 검사합니다. 인수로 게이트웨이 체크아웃 경로를 지정합니다.

```bash
bash src/tests/run.sh
bash src/tests/run.sh ../x3-mqtt-gateway
```
