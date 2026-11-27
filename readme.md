# X3 MQTT Mock UI

소프트웨어 버전 **0.1** · [버전 기록](sw_version.md)

손님 앱, 관리자 FMS, 차량 현장 버튼이 한 적재함 문을 어떻게 공유하는지 확인하는 브라우저 GUI입니다. 시험 대상은 차량 `sim-01`의 1번 문과 주문 `demo-order-1`입니다.

## 단독 실행

macOS 또는 Ubuntu에서 저장소 루트의 명령을 실행합니다. Bash와 C++17 컴파일러가 필요합니다. macOS에서는 Xcode Command Line Tools, Ubuntu에서는 `g++`를 사용할 수 있습니다. 빌드에는 저장소에 포함된 JsonCpp를 사용합니다.

```bash
bash src/gui.sh local
```

터미널의 `GUI_READY` 다음에 표시되는 주소를 엽니다. 손님 앱에서 **버튼 사용 요청**을 누르면 잠금이 유지되고 현장 버튼 권한이 생깁니다. 현장 버튼을 한 번 누르면 열리고, 완전히 열린 뒤 다시 누르면 닫힙니다. 이 과정을 도어 상태와 조작 이력에서 확인할 수 있습니다.

## 아키텍처

- **브라우저와 HTTP 서버** — `src/gui_main.cpp`의 C++17 서버가 루프백 주소에 화면을 제공합니다. `src/render.cpp`는 화면을 구성하고, `src/web/scenario.js`는 문 위치·상태·시험 조건을 갱신합니다. HTTP 포트는 자동 배정하며 `NT1_GUI_PORT`로 고정할 수 있습니다.
- **GUI와 FMS** — `src/engine.cpp`의 작업 스레드가 조작과 상태 조회를 처리합니다. `src/fms.cpp`는 조작을 권한 요청, 도어 명령 또는 모의 입력으로 변환하고 같은 `requestId`의 응답을 확인합니다.
- **로컬 모드** — 한 프로세스 안에서 FMS가 `src/door.cpp`의 Edge와 모의 도어 제어기(DCU)를 호출합니다. 개발자 한 명이 브로커 없이 전체 화면 동작을 재현할 수 있습니다.
- **MQTT 모드** — GUI/FMS의 `src/mqtt.cpp`가 Mosquitto CLI로 브로커에 연결합니다. 별도의 게이트웨이에서 실행하는 Ubuntu Edge가 명령을 판단하고 모의 DCU 피드백을 반환합니다. GUI는 정상 연결에서 약 1초마다 `REQUEST_STATUS`를 전송합니다. 명령 ACK는 접수를 뜻하며, 열림·닫힘 표시는 Edge가 회신한 상태를 따릅니다.

### 두 장비 연결

Mac에 Mosquitto를 설치합니다(`brew install mosquitto`). 같은 Wi-Fi에서 시험하거나, VPN을 쓸 경우 두 장비가 도달할 수 있는 Mac의 IPv4 주소를 지정합니다. 다음 명령은 Tailscale을 사용하는 Mac의 예입니다.

```bash
MAC_VPN_IP="$(/Applications/Tailscale.app/Contents/MacOS/Tailscale ip -4)"
[[ -n "$MAC_VPN_IP" ]] && env -u MQTT_HOST NT1_BIND_IP="$MAC_VPN_IP" MQTT_PORT=18883 bash src/gui.sh mqtt
```

Ubuntu 게이트웨이 저장소에서 `env -u MQTT_HOST bash src/ubuntu.sh`를 실행하고 같은 주소와 시험 계정 암호를 입력합니다. 브라우저에서 **Edge 연결**과 **Edge 적용값**을 확인합니다. 기존 브로커를 사용할 때는 양쪽에 같은 `MQTT_HOST`와 `MQTT_PORT`를 지정합니다. 게이트웨이의 설치·버튼 실행법은 함께 배포한 저장소에 있습니다. [X3 MQTT Gateway](https://github.com/vin-nt1/x3-mqtt-gateway)

### 시험 조건과 피드백

- 오른쪽 표에서 13개 조건을 편집합니다. 드롭다운 8개는 선택 즉시, 숫자 5개는 마지막 입력 약 0.3초 뒤에 전송합니다. **Edge 적용값** 열은 Edge가 회신한 값입니다.
- **개방**에는 P단, 정차, E-Stop 해제, EPB 체결, 스로틀 0%, 종방향 가속도 −0.2~+0.2 m/s²(양 끝 포함), 유효한 섀시 신호, 정상 DCU, 장애물·도어 고장 없음이 필요합니다. 손님은 버튼 권한을 먼저 요청하고 관리자는 원격 개방을 요청할 수 있습니다.
- **닫기**에는 정차, 유효한 섀시 신호, E-Stop 해제, 정상 DCU, 장애물·도어 고장 없음이 필요합니다. 모의 도어는 이동 중 조건이 깨지면 중간 정지하고, 원인을 해소한 뒤 닫기 요청으로 복구합니다.
- **고정 판정**은 정상 DCU, 닫힘 위치, 고장·장애물 없음, 래치 또는 락의 ON 피드백을 요구합니다. 래치와 락에 적용한 OR 조건은 벤치용 가정입니다. 주행 모드·배터리·브레이크·방향지시등은 관찰값입니다.
- 기본값에서 손님 권한을 받은 뒤 기어를 D로 바꾸면 권한이 해제됩니다. P로 복구한 후 현장 버튼을 눌러 새 권한이 필요한지 확인할 수 있습니다.

## 프로토콜과 배포 파일

업무 토픽은 `nt1/lab-full/sim-01/` 아래의 `door/arm`, `door/cmd`, `door/ack`, `door/event`, `door/status`, `sys/status`입니다. 모의 조건 변경은 `nt1-sim/lab-full/sim-01/input`과 같은 경로의 `ack`를 사용합니다. 프로토콜 원문은 서버와 차량 간 도어·차량 상태 인터페이스를 기술합니다. [프로토콜 ICD rev 0.2, 34쪽](docs.pdf)

`src/`에 C++ 소스, `src/web/`에 브라우저 자산, `lib/jsoncpp/`에 JsonCpp 1.9.5 소스와 라이선스, `src/tests/`에 HTTP·프로세스 회귀 검사가 있습니다. MQTT 연결에는 외부 명령 `mosquitto_pub`과 `mosquitto_sub`가 필요합니다. [JsonCpp 라이선스](lib/jsoncpp/LICENSE) · [소프트웨어 버전과 검증 범위](sw_version.md)

## 회귀 검사

Ubuntu/WSL에서 Python 3와 C++17 컴파일러로 실행합니다. 첫 명령은 이 저장소만 사용합니다. 두 번째 명령은 게이트웨이도 빌드해 독립 프로세스 간 통신, 현장 버튼, 주기적 상태 조회, Edge 중단 처리를 검사합니다. 인수로 게이트웨이 체크아웃 경로를 지정합니다.

```bash
bash src/tests/run.sh
bash src/tests/run.sh ../x3-mqtt-gateway
```
