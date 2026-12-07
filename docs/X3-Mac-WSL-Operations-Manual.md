# X3 가상차량 현장 실행 매뉴얼

맥북의 운영 GUI와 Windows PC의 Ubuntu에서 실행하는 차량 게이트웨이(Edge)를 같은 MQTT 브로커에 연결하는 절차입니다. 업체가 운영하는 브로커를 쓰거나, 독립 시험망에서 맥북을 브로커로 사용할 수 있습니다. CAN 장비 없이 샘플 기록으로 검사할 수 있습니다. 현장 담당자는 먼저 1~5절의 도어 왕복을 확인하고, 이어서 6절의 CAN 수신 결과를 확인합니다.

**적용 기준 · 2026-12-04**　GUI와 게이트웨이 모두 상호 인증(mTLS) 변경이 포함된 커밋을 사용합니다. 배포 태그 `v0.3`은 암호 방식을 사용하므로 이 절차와 호환되지 않습니다. 실제 수신 예시는 [MQTT 메시지 예시](MQTT-Output.txt)에 있습니다. 통신 규격은 [ICD 초안 rev 0.2](NT1-Edge-MQTT-ICD-Door-Control-and-Vehicle-Status-rev0.2-draft.pdf)입니다.

## 1. 장비와 주소를 정하기

업체 브로커에 연결할 때는 맥북과 Ubuntu에서 업체가 지정한 서버 주소와 TCP 포트에 접속할 수 있어야 합니다. 아래 표와 LAN 점검 명령은 맥북이 직접 브로커를 운영하는 경우의 예시입니다.

| 장비 | 실행할 것 | 주소 예시 | 용도 |
|---|---|---|---|
| Wi-Fi 공유기 | 두 PC를 같은 시험 LAN에 연결 | `192.168.10.1` | Windows의 **기본 게이트웨이**. MQTT 목적지는 맥북 |
| 맥북 | Mosquitto 브로커, GUI/FMS, 브라우저 | `192.168.10.20` | Ubuntu가 연결할 `MQTT_HOST`, TCP `8883` |
| Windows PC | WSL 2와 Ubuntu 22.04 | `192.168.10.30` | 가상차량 호스트. Ubuntu에서 맥북 방향으로 연결 |
| 맥북 브라우저 | 운영 데스크와 신호 진단 화면 | `GUI_READY`에 표시되는 `127.0.0.1` URL | GUI의 HTTP 포트는 자동 배정 |

세 IPv4 주소는 예시입니다. 현장에서는 아래 명령으로 확인한 주소를 사용합니다. 맥북과 Windows를 같은 Wi-Fi 또는 상호 통신 가능한 유선 LAN에 연결합니다. 게스트망의 장치 간 격리·회사망의 VLAN 정책이 켜져 있으면 같은 SSID에서도 통신이 차단될 수 있습니다. 맥북 방화벽에서 시험 LAN으로부터 Mosquitto의 인바운드 TCP `8883`을 허용합니다. 이 구성은 Ubuntu가 연결을 시작하므로 WSL 인바운드 포트 전달이나 공유기의 인터넷 포트포워딩이 필요하지 않습니다. GUI는 맥북의 브라우저로 엽니다. [Microsoft WSL 네트워킹](https://learn.microsoft.com/en-us/windows/wsl/networking)

**맥북 터미널**에서 물리 Wi-Fi 주소와 기본 경로를 확인합니다.

```bash
networksetup -listallhardwareports
wifi_if=$(networksetup -listallhardwareports | awk '/Hardware Port: (Wi-Fi|AirPort)/ {getline; print $2; exit}')
ipconfig getifaddr "$wifi_if"
route -n get default | awk '/gateway:|interface:/'
```

유선 또는 VPN이면 상대가 도달할 인터페이스의 IPv4를 선택합니다. **Windows PowerShell**에서는 `ipconfig`로 실제 네트워크 어댑터의 IPv4와 기본 게이트웨이를 확인합니다. WSL 안의 `ip route`가 보여 주는 기본 게이트웨이는 NAT 환경의 가상 주소일 수 있습니다. 양쪽 시계의 자동 시간 설정도 켭니다. Edge는 너무 오래됐거나 미래로 표시된 명령을 `EXPIRED`로 거절합니다.

## 2. 설치와 소스 준비

**맥북 · GUI 저장소**. 먼저 이 매뉴얼이 들어 있는 GUI 작업본을 `$HOME/nt1/x3-mqtt-mock-ui`에 준비합니다. Apple Command Line Tools(`c++`, `git`), Bash, Homebrew, Mosquitto가 필요합니다. `xcode-select -p`로 설치 여부를 확인하고, 없으면 `xcode-select --install` 후 설치 창을 완료합니다. `brew`가 없으면 공식 설치 안내와 마지막에 표시되는 PATH 설정을 따릅니다. [Apple Command Line Tools](https://developer.apple.com/documentation/xcode/installing-the-command-line-tools/) · [Homebrew 설치](https://brew.sh/) · [Mosquitto 패키지](https://formulae.brew.sh/formula/mosquitto)

```bash
brew install mosquitto openssl@3
export PATH="$(brew --prefix openssl@3)/bin:$PATH"
command -v c++ git openssl mosquitto_sub mosquitto_pub
cd "$HOME/nt1/x3-mqtt-mock-ui"
ls src/mqtt_tls.sh src/broker.acl docs/MQTT-Output.txt
```

두 장비에 이 매뉴얼이 포함된 작업본을 복사해 둡니다. 예시는 맥북 GUI와 Ubuntu 게이트웨이를 각각 `$HOME/nt1/` 아래에 둔 경우입니다. 다른 경로라면 이후의 `cd` 경로도 바꿉니다. Git으로 받은 경우 각 저장소에서 `git log -1 --oneline`으로 시험한 커밋을 기록합니다.

**Windows · 관리자 PowerShell**. WSL이 설치돼 있으면 `wsl -l -v`로 Ubuntu 이름과 VERSION 2를 먼저 확인합니다. 처음 설치하는 경우 아래 첫 명령을 실행하고, Windows에서 요구하면 재시작합니다. 배포판의 첫 실행에서 Ubuntu 사용자와 암호를 만듭니다. [Microsoft WSL 설치](https://learn.microsoft.com/en-us/windows/wsl/install)

```powershell
wsl --install -d Ubuntu-22.04
wsl -l -v
wsl -d Ubuntu-22.04
```

**Ubuntu · 게이트웨이 저장소**. 아래 명령은 Ubuntu Bash에서 실행합니다. `mosquitto-clients`는 Edge 송수신, `netcat-openbsd`는 연결 확인, `flock`·`timeout`·`mkfifo`는 도어 실행 스크립트, CMake는 CAN 도구 빌드, `can-utils`의 `candump`는 실제 SocketCAN 입력에 사용합니다. 샘플 재생에는 CAN 인터페이스가 없어도 됩니다.

```bash
sudo apt update
sudo apt install openssl build-essential cmake git ca-certificates mosquitto-clients netcat-openbsd util-linux coreutils can-utils iproute2 file
command -v c++ cmake mosquitto_pub mosquitto_sub nc flock timeout mkfifo candump
```

Ubuntu 홈에 같은 변경의 게이트웨이 작업본을 준비합니다. 회사 비공개 저장소를 내려받으려면 읽기 권한이 필요합니다.

```bash
cd "$HOME/nt1/x3-mqtt-gateway"
ls src/mqtt_tls.sh src/broker.acl docs/MQTT-Output.txt
bash src/build.sh
cmake -S src/can -B src/build/can -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=OFF
cmake --build src/build/can --target nt1-can-publish --parallel 2
```

`src/build.sh`는 도어 프로그램 `src/nt1`을 컴파일합니다. CMake 명령은 CAN 송신기, DBC 디코더, X3 상태 조합기를 만듭니다. JsonCpp는 `lib/`에 포함되어 있습니다. 첫 CMake 구성은 고정된 dbcppp 소스를 내려받아 SHA-256을 확인합니다. 오프라인에서는 동일 커밋 `b520607559223ac02a7ca87d47b4932cd9f3d21b`의 소스 디렉터리를 준비해 구성 명령에 `-DFETCHCONTENT_SOURCE_DIR_DBCPPP=/실제/경로`를 추가합니다. Python은 개발 PC에서 회귀 검사와 업체 값 대조를 실행할 때 사용합니다.

### 처음 한 번 · 장비에 인증서 준비

**기본 절차는 외주 업체 발급입니다.** 업체에 MQTT 서버 주소·포트, 장비별 인증서 발급 방식, 신뢰할 CA 인증서(필요한 중간 인증서 포함), 만료일 및 갱신 창구를 확인합니다. 아래 이름은 현재 시험 환경 기준입니다.

1. **장비 등록.** GUI는 `nt1-server`, 가상차량은 `sim-01`로 요청합니다. 실차는 배정된 차량 ID를 사용합니다. 업체가 발급 요청서(CSR)를 받는 방식이면 각 장비에서 `bash src/bench-certs.sh request "$HOME/.nt1-demo/certs" 장비ID`를 한 번 실행해 `client.csr`만 업체에 보냅니다. 실차용 개인키 `client.key`는 오린에서 생성해 그 장비에 보관합니다. 업체가 장비에 미리 설치했다면 설치 경로와 장비 ID를 확인합니다.
2. **발급 결과 설치.** 각 장비에 해당하는 서명된 인증서를 아래의 `client.crt`로, MQTT 서버를 신뢰하는 데 필요한 CA 인증서를 `ca.crt`로 설치합니다. `client.key`는 발급 요청 때 만든 키와 짝을 이뤄야 합니다.
3. **서버 위치에 따라 실행.** 업체가 MQTT 서버도 운영하면 맥북과 Ubuntu 모두 `MQTT_HOST`에 업체 주소를 지정하고 3~4절의 기존 브로커 접속 절차를 따릅니다. 맥북이 브로커를 운영하면 실제 접속 주소가 SAN에 들어간 서버 인증서도 업체에 요청합니다. 이때 맥북의 `broker-certs/ca.crt`에는 차량과 GUI 인증서를 검증할 CA를 둡니다.

| 장비와 용도 | 기본 디렉터리 | 필요한 파일 |
|---|---|---|
| 맥북 브로커 | `~/.nt1-demo/broker-certs/` | `ca.crt`, `broker.crt`, `broker.key` |
| 맥북 GUI/FMS 및 구독기 | `~/.nt1-demo/certs/` | `ca.crt`, `client.crt`, `client.key`. 인증서 CN은 `nt1-server` |
| Ubuntu 가상차량 Edge 및 CAN 송신기 | 해당 Ubuntu 사용자의 `~/.nt1-demo/certs/` | 같은 파일명. 차량 인증서 CN은 `sim-01` |

업체 인증서 설치 후 각 장비의 저장소 루트에서 Bash로 아래를 실행합니다. 첫 명령은 CA·인증서·개인키 파일을 읽을 수 있는지 검사합니다. 이어서 출력되는 인증서의 CN이 위 표의 장비와 일치하는지, 현재 시각이 유효기간 안에 있는지 확인합니다. `src/ubuntu.sh`는 고정된 `lab-full/sim-01` 토픽을 사용하므로 이 시연에는 해당 차량 권한이 필요합니다.

```bash
source src/mqtt_tls.sh && openssl x509 -in "$MQTT_CERT" -noout -subject -issuer -dates
```

### 선택 사항 · 독립 시험용 인증서를 직접 발급할 때

업체 발급 인증서를 설치한 장비는 3절로 이동합니다. 아래 A~D는 별도 시험망에서 맥북이 발급기관 역할까지 맡는 경우의 예시입니다.

**A. Ubuntu에서 가상차량 요청서 생성.** WSL의 Linux 홈에서 실행합니다. 생성된 `client.csr`만 승인된 파일 전달 수단으로 맥북의 `~/Downloads/sim-01.csr`에 전달합니다.

```bash
cd "$HOME/nt1/x3-mqtt-gateway"
bash src/bench-certs.sh request "$HOME/.nt1-demo/certs" sim-01
```

**B. 맥북에서 시험 인증서 발급.** 아래 IP를 맥북의 실제 LAN IPv4로 바꿉니다. `IP:` 뒤의 값은 Ubuntu가 접속할 서버 주소입니다. DNS로 운영하면 `DNS:실제호스트명`으로 발급하고 양쪽의 `MQTT_HOST`도 같은 이름을 사용합니다. 예제는 독립된 시험 CA를 사용합니다. 회사 CA가 있으면 그 발급 절차를 따릅니다.

```bash
cd "$HOME/nt1/x3-mqtt-mock-ui"
export PATH="$(brew --prefix openssl@3)/bin:$PATH"
ca="$HOME/.nt1-demo/bench-ca"
broker="$HOME/.nt1-demo/broker-certs"
gui="$HOME/.nt1-demo/certs"
bash src/bench-certs.sh init-ca "$ca"
bash src/bench-certs.sh request-broker "$broker" nt1-broker
bash src/bench-certs.sh sign-broker "$ca" nt1-broker "$broker/broker.csr" "$broker/broker.crt" IP:192.168.10.20
bash src/bench-certs.sh request "$gui" nt1-server
bash src/bench-certs.sh sign-client "$ca" nt1-server "$gui/client.csr" "$gui/client.crt"
bash src/bench-certs.sh sign-client "$ca" sim-01 "$HOME/Downloads/sim-01.csr" "$HOME/Downloads/sim-01.crt"
install -m 644 "$ca/ca.crt" "$broker/ca.crt"
install -m 644 "$ca/ca.crt" "$gui/ca.crt"
```

**C. Ubuntu에 발급 결과 설치.** 맥북의 `sim-01.crt`와 시험 CA의 공개 파일 `ca.crt`를 Ubuntu의 `~/Downloads/`에 전달합니다. 맥북에 남은 CA 개인키 `ca.key`는 발급 담당자가 보관합니다.

```bash
cd "$HOME/nt1/x3-mqtt-gateway"
certs="$HOME/.nt1-demo/certs"
install -m 644 "$HOME/Downloads/sim-01.crt" "$certs/client.crt"
install -m 644 "$HOME/Downloads/ca.crt" "$certs/ca.crt"
chmod 600 "$certs/client.key"
openssl verify -purpose sslclient -CAfile "$certs/ca.crt" "$certs/client.crt"
openssl x509 -in "$certs/client.crt" -noout -subject -dates
```

**D. 다음 실행부터.** 프로그램은 기본 경로에서 인증서를 읽습니다. 디렉터리를 바꾸면 `NT1_CERT_DIR`, 파일을 개별 지정하면 `MQTT_CA`·`MQTT_CERT`·`MQTT_KEY`를 사용합니다. 브로커의 인증서 디렉터리는 `NT1_BROKER_CERT_DIR`입니다. 발급 도구는 기존 키와 인증서를 덮어쓰지 않습니다. 시험용 장비 인증서 유효기간은 825일입니다. 만료 전에 새 디렉터리에서 요청서를 만들고 서명 결과를 확인한 뒤 새 파일을 적용하고 해당 프로세스를 재시작합니다. 발급·갱신은 수동입니다.

## 3. 브로커를 선택하고 맥북 GUI 시작

**접속값 설정.** 브로커 운영 방식에 맞는 블록 하나를 선택해 맥북 터미널 A·C와 Ubuntu 터미널 B·D 각각에서 실행합니다. 새 터미널에는 다른 창에서 설정한 환경 변수가 전달되지 않습니다. 인증서 경로를 별도로 지정했다면 각 터미널에서 해당 장비의 경로도 설정합니다.

**업체 브로커**를 쓰면 아래 예시를 업체가 지정한 서버 주소와 포트로 바꿉니다. DNS 이름으로 발급된 서버 인증서는 그 이름으로 접속합니다.

```bash
export MQTT_HOST=mqtt.example.invalid    # 업체가 제공한 서버 주소로 교체
export MQTT_PORT=8883                   # 업체가 지정한 포트
```

**맥북 시험 브로커**를 쓰면 아래 예시를 서버 인증서의 SAN에 등록된 맥북 LAN IPv4 또는 DNS 이름으로 바꿉니다. DNS 이름은 두 장비에서 같은 맥북으로 해석되어야 합니다.

```bash
export MQTT_HOST=192.168.10.20
export MQTT_PORT=8883
```

**맥북 터미널 A**에서 GUI 저장소로 이동한 뒤 선택한 방식의 시작 명령 하나를 실행합니다.

```bash
cd "$HOME/nt1/x3-mqtt-mock-ui"
```

- **업체 브로커** — `bash src/gui.sh mqtt`. GUI가 지정된 서버에 클라이언트로 접속합니다.
- **맥북 시험 브로커** — `env -u MQTT_HOST NT1_BIND_IP="$MQTT_HOST" bash src/gui.sh mqtt`. GUI가 해당 LAN IP에 시험 브로커를 시작한 뒤 접속합니다. 맥북에서 DNS 인증서를 쓰는 경우에는 `NT1_BIND_IP`에 맥북 LAN IP를 지정해 `bash src/broker.sh --background`로 브로커를 먼저 시작하고, `MQTT_HOST`를 인증서의 DNS 이름으로 설정한 상태에서 `bash src/gui.sh mqtt`를 실행합니다.

이전 `v0.3` 시험 브로커(기본 포트 18883)를 종료할 때는 맥북에서 `~/.nt1-demo/broker.pid`의 PID와 실행 명령을 대조한 뒤 해당 프로세스만 중지합니다.

맥북 브라우저에서 `GUI_READY`에 표시된 주소를 엽니다. 맥북 시험 브로커의 로그는 `~/.nt1-demo/broker.log`입니다. 브로커는 인증서 CN을 사용자 이름으로 사용하며 `src/broker.acl`에서 토픽 권한을 읽습니다. [Mosquitto 인증 설정](https://mosquitto.org/man/mosquitto-conf-5.html)

## 4. Windows에서 도달성 확인 후 가상차량 시작

**Windows PowerShell**에서 3절에서 선택한 브로커 주소와 포트로 검사합니다. 아래 값은 맥북 시험망 예시입니다. `TcpTestSucceeded : True`이면 해당 TCP 포트에 도달한 것입니다.

```powershell
$mqttServer = '192.168.10.20'
$mqttPort = 8883
Test-NetConnection -ComputerName $mqttServer -Port $mqttPort
```

**Ubuntu 터미널 B**에서 3절의 접속값을 설정한 뒤 아래를 실행합니다. `nc`가 성공하면 Edge가 차량 인증서로 연결해 시작 점검 메시지를 발행합니다.

```bash
cd "$HOME/nt1/x3-mqtt-gateway"
nc -vz -w 3 "$MQTT_HOST" "$MQTT_PORT" && bash src/ubuntu.sh
```

`Edge starting at … · sim-01`이 뜨면 이 터미널을 계속 열어 둡니다. Edge가 `sys/status`와 `door/status`를 발행하고 GUI는 약 1초마다 상태를 조회합니다. `bash src/gui.sh local`은 한 프로세스 모드이므로 두 장비 시험에서는 `mqtt`를 선택합니다.

## 5. 도어 결과 확인과 수정 후 재검증

맥북 터미널 A의 GUI와 Ubuntu 터미널 B를 유지합니다. **맥북 터미널 C**에서 `bash`를 한 번 실행한 뒤 아래 명령으로 구독합니다. 새 Bash에서 3절과 같은 브로커 주소와 포트를 설정합니다. `-R`은 이미 보관돼 있던 마지막 메시지를 제외하므로 이번 시험에서 새로 들어온 결과를 볼 수 있습니다. [Mosquitto 구독 명령](https://mosquitto.org/man/mosquitto_sub-1.html)

```bash
cd "$HOME/nt1/x3-mqtt-mock-ui"
source src/mqtt_tls.sh && mosquitto_sub "${mqtt_args[@]}" -q 1 -R -v -t 'nt1/lab-full/sim-01/#'
```

| 조작 | 화면과 MQTT에서 확인할 합격 기준 |
|---|---|
| GUI 연결 후 초기 상태 확인 | 새 `sys/status`의 `state=ONLINE`, `door/status`의 `doors[0].state=CLOSED_LOCKED`. 정상 초기 조건에서 `armed=false`, `doorSecure=true` |
| GUI의 손님 **잠금 해제** 누름 | `door/arm`과 같은 `requestId`로 `door/ack`의 `result=ACCEPTED`. 이어 `armed=true`. 버튼을 누르기 전 물리 상태는 `CLOSED_LOCKED` |
| **Ubuntu 터미널 D**에서 `cd "$HOME/nt1/x3-mqtt-gateway"` 후 `bash src/button.sh` 실행 | D에 `Local simulated button pressed.`, C에 `OPEN_STARTED` → `OPENED`, 상태 `OPEN`. 열림 이벤트의 `initiator=DOOR_BUTTON`, `armedBy=GUEST_PHONE` |
| 완전히 열린 뒤 D에서 같은 명령 한 번 더 실행 | `CLOSED` → `LOCKED`. 상태가 `CLOSED_LOCKED`, `armed=false`, `doorSecure=true`로 복귀 |

`ACCEPTED`는 요청 접수입니다. 개폐 완료 판정에는 뒤따르는 `door/event`와 `door/status`를 사용합니다. 터미널 D는 B와 같은 Ubuntu 사용자로 실행합니다. `NT1_DEMO_RUNTIME`을 바꿨다면 두 터미널에 동일하게 설정합니다.

**조건 변경 예시.** 문이 닫히고 권한이 해제된 상태에서 GUI의 시험 조건에서 기어를 `D`로 바꾸고 **Edge 적용값**이 `D`인지 확인합니다. 잠금 해제를 다시 요청하면 GUI에는 ‘기어가 P가 아닙니다.’, MQTT ACK에는 `reason=GEAR_NOT_P`가 표시됩니다. 기어를 `P`로 복구하고 새로 잠금 해제를 요청한 뒤 위 표를 반복합니다. 화면의 시험 조건과 방향지시등은 모의 Edge 값입니다. 실제 CAN 재생 결과는 아래의 별도 토픽에서 봅니다.


### USB 시리얼로 도어 시험하기

게이트웨이 저장소에서 `git fetch origin`과 `git switch feature/can-lock-feedback`를 실행해 시리얼 구현이 포함된 브랜치를 선택합니다.

Ubuntu(WSL 포함)의 게이트웨이에서 아래 명령을 실행합니다. 모의 DCU와 Edge는 각각 C++17 프로그램입니다. 같은 Ubuntu 안에서 가상 시리얼 포트 한 쌍을 만들기 때문에 CAN 장비, `vcan`, `socat` 설치 없이 시험할 수 있습니다. GUI는 맥북에서 3절의 MQTT 모드로 시작하고 각 장비의 mTLS 인증서를 준비합니다.

1. Ubuntu 터미널 A에서 게이트웨이 저장소 루트로 이동해 모의 DCU를 시작합니다.

   ```bash
   bash src/build.sh
   ./src/nt1 mock-serial-dcu
   ```

   첫 줄에 `SERIAL_PORT=/dev/pts/3`처럼 포트 이름이 표시됩니다. 터미널 A를 열어 둡니다.
2. 같은 Ubuntu의 터미널 B에서 게이트웨이 저장소 루트로 이동해 Edge를 시작합니다.

   ```bash
   MQTT_HOST=192.168.10.20 bash src/ubuntu.sh --serial /dev/pts/3
   ```

   IP는 인증서에 등록된 브로커 주소로, 포트는 A에 표시된 값으로 바꿉니다. 첫 도어 상태를 받으면 `dcuLink=OK`, `state=CLOSED_LOCKED`가 됩니다.
3. 맥북 GUI에서 **잠금 해제**를 누릅니다. Edge가 시리얼로 요청을 보내고 모의 DCU가 요청 번호를 되돌려 줍니다. MQTT의 같은 `requestId`에서 `door/ack.result=ACCEPTED`, `CLOSED_UNLOCKED`, `armed=true`를 확인합니다. 이때 문은 닫혀 있습니다.
4. **터미널 A**에 `press`를 입력하고 Enter를 누릅니다. 차량 옆 버튼 신호가 시리얼로 들어오고, Edge가 개방 조건을 검사해 열기 명령을 보냅니다. DCU가 보내는 위치에 따라 GUI가 `OPENING`, `OPEN`을 표시합니다. 완전히 열린 다음 다시 `press`를 입력합니다. `CLOSING`, `CLOSED_UNLOCKED`, `CLOSED_LOCKED`를 거쳐 `armed=false`, `doorSecure=true`가 되면 한 주기가 완료됩니다. GUI 현장 버튼과 FIFO 버튼은 Edge에 직접 시험 입력을 넣는 방법입니다. DCU에서 출발하는 버튼 신호를 확인할 때는 터미널 A를 사용합니다.
5. A에서 Ctrl+C를 눌러 DCU를 종료합니다. Edge는 `dcuLink=LOST`, `state=UNKNOWN`, `doorSecure=false`를 보고하고 버튼 허가를 해제합니다. 가상 포트를 다시 만들었거나 USB를 분리했다면 B를 종료하고 새 장치 경로로 1~2단계를 반복합니다. 개발 PC에서 `bash src/tests/run.sh`를 실행하면 시리얼 정상 왕복, 프레임 분할, 잘못된 응답, 시간 초과와 단절을 재검사합니다.

**USB 어댑터로 벤치 시험.** 시험 장치 두 대가 서로 연결된 경우 각 Ubuntu에서 `ls -l /dev/serial/by-id/`로 자기 어댑터의 경로를 확인합니다. 모의 DCU 쪽은 `./src/nt1 mock-serial-dcu /dev/ttyUSB0`, Edge 쪽은 `bash src/ubuntu.sh --serial /dev/ttyUSB0`처럼 각자의 포트를 지정합니다. USB CDC 장치는 `/dev/ttyACM0`로 보일 수 있습니다. 직렬 포트 읽기·쓰기 권한이 필요합니다. 벤치 기본값은 115200 baud, 8N1, 흐름 제어 없음입니다. `NT1_SERIAL_BAUD`로 양쪽을 9600, 19200, 38400, 57600, 115200 중 같은 값으로 설정할 수 있습니다. 실물 DCU의 배선·전기 규격과 패킷 형식은 업체 확인이 필요합니다.

**시리얼 시험 규격.** 한 줄은 11비트 ID 세 자리, `#`, 0~8바이트의 16진수 데이터, 줄바꿈(LF)입니다. 수신은 CRLF도 허용합니다. 예를 들어 `6D2#0003`은 닫힘·잠금 위치에서 래치와 락이 모두 켜진 상태입니다. 아래 값은 두 벤치 프로그램이 공유하는 임시 약속입니다.

- `6D0`은 Edge → DCU 명령입니다. 첫 바이트 01은 잠금 해제이며 4바이트 요청 번호(하위 바이트 먼저)가 뒤따릅니다. 04·05·06은 각각 열기·닫기·정지입니다.
- `6D1`은 DCU → Edge 잠금 응답입니다. 02는 잠금 유지, 03은 해제이며 같은 요청 번호를 돌려줍니다. 300 ms 이내에 일치하는 응답이 있어야 버튼 허가가 생깁니다.
- `530`은 DCU → Edge 버튼입니다. 8바이트 중 첫 바이트 01은 누름, 두 번째는 누름 카운터입니다. 같은 카운터의 연속 수신은 한 번으로 처리합니다.
- `6D2`는 DCU → Edge 상태입니다. 첫 바이트 00~06은 순서대로 닫힘·잠금, 닫힘·해제, 열리는 중, 열림, 닫히는 중, 중간 정지, 고장입니다. 두 번째 바이트의 비트 0·1·2는 각각 래치·잠금·장애물입니다. 모의 DCU는 변경 시와 약 100 ms마다 전송합니다. 500 ms 동안 유효한 상태가 없으면 Edge가 통신 단절로 처리합니다.
- `6DF`는 모의 DCU에 연결 손실·복구, 장애물, 센서 시험값을 주입하는 시험 전용 ID입니다. 실제 DCU용 규격은 업체의 송수신 예시·ID 배치·체크섬·타임아웃으로 별도 확정합니다.

열기·닫기는 시리얼에 쓴 뒤에도 DCU 위치를 기다립니다. 시험 기준 2초 안에 완료 위치를 받지 못하면 `MOTION_TIMEOUT` 이벤트와 정지 요청을 보냅니다. 문이 열렸는지는 `OPENED` 이벤트 또는 상태의 `OPEN`으로 확인합니다.

섀시 속도·방향지시등을 읽는 CAN/DBC 경로는 6절을 따릅니다. 시리얼 벤치의 도어 MQTT에는 `simulated=true`가 붙으며, 개폐 판단에 쓰는 섀시 값은 GUI 시험 시나리오에서 옵니다.

**검증 기록 · 2026-12-07.** Ubuntu 22.04/WSL에서 인증서가 필요한 Mosquitto 브로커, MQTT 모드 GUI, Edge, 가상 시리얼 DCU를 별도 프로세스로 실행했습니다. GUI 잠금 해제 후 `CLOSED_UNLOCKED`, DCU 터미널 버튼으로 `OPEN`과 재잠금, DCU 종료 후 `UNKNOWN`을 MQTT와 GUI 양쪽에서 확인했습니다. 실제 USB 배선과 실물 DCU 검증은 업체 사양 수령 후 진행합니다.

## 6. CAN 기록을 MQTT로 재생하고 결과 확인

**디코더만 먼저 점검할 때**는 Ubuntu에서 아래를 실행합니다. 로컬 로그 검사이므로 MQTT 접속 없이 진행할 수 있습니다.

```bash
cd "$HOME/nt1/x3-mqtt-gateway"
sample=src/can/samples/x3-can0
src/build/can/nt1-can-decode --decoded-only "$sample/X3_CAN0_vehicle_signals.dbc" can0 "$sample/synthetic.candump"
```

정상이면 JSON 8줄이 출력됩니다. 기록 시각 `1.020000`의 속도는 9.0 km/h이고 `1.102000`은 좌측 `OFF`, 우측 `ON`입니다. 여기까지 맞으면 다음 단계에서 MQTT 수신을 따로 확인할 수 있습니다.

속도 경계값도 직접 확인할 수 있습니다. 아래 명령의 첫 줄은 원본값 8190으로 460.6875 km/h입니다. 다음 줄의 8191은 460.74375 km/h로 DBC 상한 460.69를 초과합니다. 디코더는 계산값과 `quality=out_of_range`를 함께 기록합니다. 차량 상태 송신은 유효한 속도가 다시 들어올 때까지 멈춥니다.

```bash
printf '%s\n' '(2.000000) can0 101#FFF0000000000000' '(2.020000) can0 101#FFF8000000000000' | \
  src/build/can/nt1-can-decode --decoded-only "$sample/X3_CAN0_vehicle_signals.dbc" can0
```

도어 GUI는 현재 `veh/status`를 구독하지 않습니다. **맥북 터미널 C**에서 기존 구독을 Ctrl+C로 종료한 뒤, 앞서 설정한 Bash 배열 `mqtt_args`로 아래 구독을 **먼저** 실행합니다. 독립된 시험 브로커에서 차량 인증서의 CN과 같은 `sim-01`을 사용합니다. 재생하면 이 시험 차량의 마지막 보관 상태가 갱신됩니다.

```bash
mosquitto_sub "${mqtt_args[@]}" -q 0 -R -v -C 4 -W 60 \
  -t 'nt1/lab-full/sim-01/veh/status'
```

**Ubuntu 터미널 D**에서 다음을 실행합니다. 같은 Ubuntu 사용자의 차량 인증서를 자동으로 읽습니다. D에서도 3절과 같은 브로커 주소와 포트를 설정합니다.

```bash
cd "$HOME/nt1/x3-mqtt-gateway"
sample=src/can/samples/x3-can0
src/build/can/nt1-can-publish "$sample/X3_CAN0_vehicle_signals.dbc" can0 \
  --vehicle sim-01 --sample-veh-status --replay "$sample/synthetic.candump"
```

**합격 기준.** C에서 `schema=nt1.veh.status/1`, `vehicleId=sim-01`, `simulated=true`인 JSON **4건**을 아래 순서대로 받으면 성공입니다. 송신기의 `MQTT topic` 출력은 목적지 표시이며 구독기에서 건수와 값을 확인해야 전송 결과를 판정할 수 있습니다.

| `seq` | `motion.speedKph` (km/h) | `lamps.turnLeft` | `lamps.turnRight` |
|---|---:|---|---|
| 1 | 0.0 | false | false |
| 2 | 9.0 | false | true |
| 3 | 9.0 | true | false |
| 4 | 9.0 | true | true |

**수신 예시 · 두 번째 차량 상태**

맥북 구독기에 표시된 토픽은 `nt1/lab-full/sim-01/veh/status`입니다. 아래는 해당 메시지에서 속도와 방향지시등 필드만 발췌한 예시입니다.

```json
{
  "motion": {
    "speedKph": 9.0
  },
  "lamps": {
    "turnLeft": false,
    "turnRight": true
  }
}
```

차량 속도는 9.0 km/h이고 우측 방향지시등만 켜져 있습니다. 전체 JSON과 도어 잠금 해제 요청·응답은 [상황별 MQTT 메시지 예시](MQTT-Output.txt)에서 확인할 수 있습니다.

새 구독으로 마지막 상태를 확인하려면 C에서 같은 토픽에 `mosquitto_sub "${mqtt_args[@]}" -q 0 -W 5 -C 1 -F '%r %p' -t 'nt1/lab-full/sim-01/veh/status'`를 실행합니다. 앞의 `1`은 브로커가 보관한 메시지(retain)라는 뜻입니다. 재생 직후라면 본문 `seq=4`입니다.

**8개 프레임 각각을 검증할 때**는 C에서 구독 토픽과 메시지 개수를 바꾸고, D에서 `--sample-veh-status` 옵션을 빼서 같은 로그를 재생합니다.

```bash
# 맥북 C
mosquitto_sub "${mqtt_args[@]}" -q 1 -R -v -C 8 -W 60 \
  -t 'nt1-sim/lab-full/sim-01/can/can0/replay'
```

```bash
# Ubuntu D
src/build/can/nt1-can-publish "$sample/X3_CAN0_vehicle_signals.dbc" can0 \
  --vehicle sim-01 --replay "$sample/synthetic.candump"
```

네 번째 프레임 `101#0500000000000000`은 `Aurix_VehicleSpeed.value=9.0`입니다. 여섯 번째 프레임은 우측 `ON`·좌측 `OFF`입니다. `OoorOpen`의 0/1 의미는 업체 확인 전까지 원본 숫자로 남깁니다. 새 차량 기록이 오면 DBC 경로·채널·로그 경로를 교체합니다. 원본은 `candump -L` 형식이어야 합니다. 수치가 다르면 원본 프레임의 시각·채널·ID와 업체 기준값을 대조하고, DBC 단위·배율·신호 이름을 확인합니다. 제어기 버전, DBC 해시, 관측값, 기대값을 함께 기록하면 다시 재생할 수 있습니다. 개발 PC에서 `src/can/compare.py`로 같은 시각의 업체 CSV와 디코더 JSONL을 비교할 수 있습니다. [게이트웨이의 업체 기준값 대조 절차](https://github.com/vin-nt1/x3-mqtt-gateway/blob/v0.3/readme.md#차량에서-수집하고-다시-읽기)

## 7. 문제가 생겼을 때와 종료 방법

**결과가 달라졌을 때 바꿀 곳.** 시험 조건만 바꾸려면 GUI에서 해당 항목을 편집하고 **Edge 적용값**과 MQTT를 다시 확인합니다. 업체가 DBC의 ID나 배율을 수정하면 원본과 새 파일을 보관하고 같은 로그를 두 파일로 재생합니다. 신호 이름·단위 또는 서버 JSON 매핑이 바뀌면 게이트웨이의 `src/can/x3_veh_status.cpp`를 수정하고 2절 CMake 빌드와 6절의 두 구독 검사를 반복합니다. 토픽·인증·수신 필드가 달라지면 서버 설정과 ICD의 해당 항목도 함께 검토합니다.

| 증상 | 확인 방법과 조치 |
|---|---|
| Windows TCP 검사부터 실패 | 업체 브로커는 지정된 DNS·포트 및 VPN 경로를 먼저 확인합니다. 맥북 시험 브로커는 맥북이 깨어 있고 `NT1_BIND_IP`가 현재 LAN IPv4인지 확인합니다. 맥북에서 `lsof -nP -iTCP:8883 -sTCP:LISTEN`, `tail -n 30 ~/.nt1-demo/broker.log`로 리스너 주소와 오류를 확인합니다. 같은 망의 장치 간 격리와 Mac 인바운드 정책도 확인합니다. |
| Windows는 성공, Ubuntu `nc`는 실패 | Ubuntu에서 `getent ahostsv4 "$MQTT_HOST"`로 주소를 확인하고, 출력된 IPv4로 `ip route get <IPv4>`를 실행해 VPN 경로·WSL 방화벽 정책을 확인합니다. 인증서에 IP로 등록한 주소가 바뀌면 새 주소로 서버 인증서를 재발급한 뒤 브로커 바인딩과 각 터미널의 `MQTT_HOST`를 함께 바꿉니다. |
| TCP는 성공, 로그인·Edge 연결은 실패 | 리스너가 Mosquitto인지, 서버 주소가 인증서 SAN과 일치하는지, 양쪽이 기대한 CA를 신뢰하는지, 키·인증서의 쌍과 유효기간을 확인합니다. 기존 브로커에서는 시험 차량의 업무 토픽 외에 `nt1-sim/lab-full/sim-01/` 아래 입력·응답·시작 점검·동기화 토픽도 필요합니다. 브로커 로그에서 접속 성공 뒤 발행이 거절되면 클라이언트 CN과 거절된 토픽의 ACL을 대조합니다. 예를 들어 Edge 시작 점검에는 `sim-01`의 `nt1-sim/lab-full/sim-01/probe` 쓰기 권한이 필요합니다. |
| GUI는 열리지만 상태가 없거나 요청이 만료됨 | A가 `mqtt` 모드인지, B에서 Edge가 실행 중인지, 현장·차량 ID가 `lab-full/sim-01`인지 확인합니다. 두 기기의 `date -u`를 비교합니다. `door/status`의 `requestId`가 이번 요청과 일치하는지 확인합니다. |
| 두 번째 Edge가 실행되지 않거나 `No running Ubuntu Edge` | B를 유지하고 D를 같은 Ubuntu 사용자로 엽니다. 기존 Edge의 잠금과 `~/.nt1-demo/run/button` FIFO를 확인합니다. |
| 도어는 움직이는데 CAN 구독은 비어 있음 | 도어 시뮬레이션과 CAN 송신기는 별도 프로세스입니다. 6절의 C를 먼저 띄우고 D를 실행합니다. `--vehicle`, 채널, `nt1/`와 `nt1-sim/`, 재생·실시간 경로를 맞춥니다. 속도와 두 방향지시등이 500ms 안에 모두 유효해야 조합 상태가 생성됩니다. |
| `nt1-can-publish`가 없거나 `libdbcppp.so… not found` | C++ 전환 소스와 CMake 빌드 위치를 확인합니다. Ubuntu에서 `ldd src/build/can/nt1-can-decode`로 누락된 공유 라이브러리를 확인한 뒤 대상 시스템에서 다시 빌드하거나 해당 라이브러리를 배치합니다. |

**종료.** 구독기(C), Edge(B), GUI(A)를 각각 Ctrl+C로 종료합니다. GUI가 시작한 맥북 브로커는 백그라운드에 남습니다. 해당 시험 브로커만 종료하려면 맥북에서 `cat ~/.nt1-demo/mtls-broker.pid`로 PID를 확인하고, `ps -p "$(cat ~/.nt1-demo/mtls-broker.pid)" -o pid=,command=` 결과가 이번 시험의 `mosquitto -c …/.nt1-demo/mtls-broker.conf`일 때만 `kill "$(cat ~/.nt1-demo/mtls-broker.pid)"`를 실행합니다. 기존 공용 브로커는 그 운영 절차를 따릅니다.

## 8. ICD rev 0.2와 현재 구현 대조

ICD는 차량과 서버가 맞춰야 할 인터페이스 초안입니다. 시연에서 되는 기능, 생산 구현이 따라가야 할 항목, 문서 자체에서 합의할 부분을 아래에 구분했습니다. 괄호 안 쪽수는 [동봉한 원문 PDF](NT1-Edge-MQTT-ICD-Door-Control-and-Vehicle-Status-rev0.2-draft.pdf) 기준입니다.

| ICD 항목 | 현재 구현에서 확인한 동작 | 권고 |
|---|---|---|
| §4~6, §10.3~4 (3~12, 19쪽) · 권한, 토픽, 요청 식별 | 손님 arm → 현장 버튼, 관리자 원격 조작, `requestId` 대응, 10분 중복 처리, 이벤트 주체, 모의 출발 전 2초 내 새 상태 확인을 구현했습니다. 문 하나·고정 주문의 벤치이며 실서버 주문/세션 검증 및 멀티도어는 별도입니다. | 기본 흐름 유지. 시험 문서에 고정 ID와 시나리오 범위 명시. |
| §6.3, §10.3 (10~11, 19쪽) · **도어 고정** | ICD는 닫힘·래치·잠금·무고장을 모두 요구합니다. 벤치의 `doorFeedbackSecure()`는 정상 링크·닫힘·무고장·무장애물에서 **래치 또는 잠금** 하나만 참이어도 고정으로 판단합니다. 콘솔의 모의 출발 판정에도 쓰입니다. | 실차 적용 전 구현을 ICD에 맞추고 두 센서의 독립성을 검증. 센서 사양 때문에 다른 판정이 필요하면 차량/DCU·서버 담당자 승인 후 ICD 개정. |
| §5.1~5.4, §10.1, 부록 D · 명령 및 ACK | USB 시리얼 벤치는 ARM에 대응하는 잠금 응답을 최대 300 ms 기다립니다. 열기·닫기 ACK는 Edge의 전송 접수이며 완료 이벤트는 수신 위치로 판정합니다. 실제 DCU의 명령 접수 응답과 RESET_FAULT는 미구현입니다. | 아키텍처와 부록 D 도어 구간을 USB 시리얼로 갱신하고 업체 합의 후 프레임·응답 의미·시간을 명시합니다. |
| §6.3~6.4, §10.2 (10~12, 18쪽) · 상태·이벤트·안전조건 | Edge는 변경 시와 고정 10초마다 도어 상태를 발행하고, GUI가 별도로 약 1초마다 조회합니다. ICD의 이동/미고정 시 1초 자발 발행과 차이가 있습니다. `openSinceMs`·`dcuAgeMs`가 없고 실측 위치도 없습니다. 벤치에는 `STOPPED`·`MOTION_STOPPED`와 추가 거절 사유가 있으며, 개방에는 P **및** EPB, 스로틀 0, 종가속도 ±0.2 m/s² 등을 적용합니다. ICD에는 ‘P 또는 hold’가 TBC입니다. | 시연의 1초 조회와 Edge 송신 주기를 별도로 검증. 중간정지·거절 코드·개방 조건을 운영에 쓸지 합의해 ICD 상태/사유 표 갱신. |
| §7.1~7.3, 부록 D.3 (12~14, 31~32쪽) · 차량 상태와 TPMS | `veh/status`의 스키마·속도 단위·방향지시등 Boolean·QoS 0·retain을 따릅니다. 샘플은 속도/좌우 등 3개 데이터 필드만 채웁니다. 파일 재생에는 `simulated=true`, 실시간에는 `canAgeMs`가 붙습니다. 기어·배터리·DTC 등은 생략하며 `tpms/status` 송신은 없습니다. GUI 진단은 `door/status.simScenario`를 봅니다. | 부분 메시지를 서버가 받을지, 필드 생략·유효기간 초과·재생 표시를 어떻게 해석할지 ICD에 명시. 운영 필수 신호와 TPMS는 구현 및 실측. |
| §4.3, §8.1~8.2 (4~5, 15~16쪽) · 순서·상태·복구 | 모의 도어 Edge와 CAN 상태 송신기가 각자 `bootId/seq`를 만듭니다. `sys/status`는 5초 ONLINE과 축약된 OFFLINE 유언을 제공하지만 장비 상태 상세와 유언의 전체 공통 필드가 없습니다. 도어 이력은 메모리에 보관하며 재시작 복구와 오프라인 이벤트 디스크 재전송이 없습니다. | 운영 시 장치 단위 순번과 재접속·이력 보존을 구현. 송신기를 분리 운영할 계획이면 서버의 순번 해석을 ICD에서 합의. |
| §10.5, 부록 A (19~22쪽) · 인증과 권한 | 기본 8883 mTLS, 클라이언트 인증서 필수, CN 기반 시험 토픽 ACL을 사용합니다. 가상차량 인증서로 자기 차량 상태를 보내며 GUI는 nt1-server 인증서를 사용합니다. | 운영 CA, 폐기 목록, 만료 감시·자동 갱신 및 운영 ACL 배포는 별도 준비합니다. |
| 부록 C.2, C.7~9 (24~29쪽) · 오린 설치 예제 | PDF 예제는 Python 서비스 `edge.py`, Paho, python-can, cantools와 systemd 기동을 설명합니다. 현재 CAN 실행 경로는 C++17·dbcppp·Mosquitto CLI·SocketCAN/can-utils입니다. 예제의 `edge.json`과 Python 서비스 유닛을 설치하는 절차는 현재 프로그램에 적용되지 않습니다. | **배포 안내 개정 필요.** 승인된 실행 파일, 설정 방식, 서비스 단위·재시작·로그 위치, 확정된 하드웨어 구성을 부록 C 또는 별도 배포 사양에 반영. |

대조 근거는 게이트웨이의 `src/scenario.hpp`, `src/door.cpp`, `src/edge_main.cpp`, `src/fms.cpp`, `src/ubuntu.sh`, `src/can/{publish,x3_veh_status}.cpp`와 GUI의 `src/{mqtt,engine}.cpp`입니다. 생산 구현의 미완성 항목 때문에 ICD 요구를 낮출 필요는 없습니다. 다음 판에서 먼저 정할 사항은 **샘플 부분 상태의 수신 계약**, **문 상태·안전조건에 실제 사용할 센서 의미**, **C++ 배포 절차**입니다.

## 9. 오린 키트 탑재 범위와 언어

**오린의 실차 범위에는 섀시 CAN 수신과 적재함 도어 제어기(DCU)와의 양방향 통신이 모두 포함됩니다.** 현재 섀시 CAN 해석과 MQTT 상태 발행은 C++17로 구현했습니다. 도어 Edge와 USB 시리얼 송수신은 C++17입니다. 업체 실물 DCU 규격 적용과 차량 연동 검증은 남아 있습니다. 차량용 CAN 프로그램은 Python 없이 실행되며 아래 시스템 도구·라이브러리·설정·데이터를 사용합니다.

| 항목 | 언어 또는 형태 | 배치 위치와 역할 |
|---|---|---|
| `nt1-can-publish`, `nt1-can-decode`, `nt1-x3-veh-status` | 자체 C++17 실행 파일 | 오린 후보. 세 파일을 같은 디렉터리에 배치. 각각 프로세스 연결·전송 관리, DBC 해석, X3 상태 조합을 담당 |
| `nt1-chassis-state` | 자체 C++17 실행 파일 | 속도·기어·EPB를 별도로 관찰할 때만 사용. 해당 차량 프로파일과 이 대상을 별도 빌드 |
| `nt1 edge`, `ubuntu.sh` | 모의 Edge는 C++17, 기동·MQTT 중계는 Bash | 가상차량 시험용. 현재 `MockDcu`는 타이머로 열림·닫힘·잠금 피드백을 생성 |
| 오린↔DCU USB 시리얼 | Edge·모의 DCU의 시리얼 송수신은 C++17 | 가상 포트와 USB TTY를 지원합니다. 시험 규격으로 잠금·버튼·개폐·센서를 교환하며 업체 규격과 실차 검증은 대기 중입니다. |
| `libdbcppp`, JsonCpp, Mosquitto 클라이언트, `candump` | 네이티브 공유 라이브러리·포함 소스·외부 실행 도구 | DBC 디코더에 `libdbcppp` 동적 로딩 필요. CAN 송신기는 `mosquitto_pub`, 실시간 입력은 `candump`, 도어 벤치는 `mosquitto_sub`도 사용 |
| DBC, 현장 ID, 인증서·키·환경설정 | 데이터·장비 설정 | 차량/채널/펌웨어에 맞는 값과 장비별 인증 정보 사용. 차량별 개인키는 해당 장비에 보관 |
| GUI·브로커·웹 자산, Python 테스트·기준값 비교 | 맥북 서비스, 브라우저 자산, 개발용 검증 코드 | 각각 맥북/개발 PC에서 사용. 오린 CAN 송신 경로에는 포함할 필요 없음 |

### 실차 도어의 명령과 피드백

섀시 채널에서는 속도·기어 같은 차량 값을 수신합니다. 도어 전용 USB 시리얼에서는 오린과 DCU가 양방향으로 통신합니다. 섀시 샘플의 `OoorOpen` 한 비트로는 어떤 문이 어느 명령을 접수했는지, 래치와 잠금이 모두 체결됐는지 판별할 수 없습니다. [ICD §2, §5.3~6.3, 부록 D](NT1-Edge-MQTT-ICD-Door-Control-and-Vehicle-Status-rev0.2-draft.pdf)

1. 시리얼 벤치에서 손님이 GUI의 **잠금 해제**를 누르면 오린이 DCU에 해제를 요청합니다. 일치하는 해제 응답을 받으면 버튼 사용을 허가하고 닫힘·해제를 보고합니다.
2. 차량 옆 버튼을 누르면 DCU가 오린에 버튼 입력을 보냅니다. 오린은 대상 도어, 유효한 허가, 실제 차량의 정차 및 개방 조건을 확인한 뒤 DCU에 열기 명령을 보냅니다.
3. 시리얼 벤치에서 잠금 해제는 응답을 기다립니다. 열기·닫기 명령은 Edge의 전송 접수 후, DCU의 상태 프레임으로 진행과 완료를 구별합니다. 실차의 명령별 접수·거절 확인 방식은 업체 규격에서 확정합니다.
4. DCU가 열림 완료를 보고하면 오린이 MQTT로 이벤트와 상태를 보내고 GUI가 열린 문을 표시합니다. 닫을 때도 실제 닫힘·래치·잠금을 각각 확인합니다. DCU 통신이 끊기면 도어 상태는 미확인입니다.

**업체 요청 자료 · 2026-12-07 현재 미수령.** DCU 모델·펌웨어, USB 장치 종류와 드라이버, 배선·전기 규격, baud·데이터 비트·패리티·정지 비트, ASCII/바이너리 구분과 프레임 경계·길이, CAN ID 폭·방향·데이터 배치·요청 번호·체크섬, 버튼/위치/래치/잠금 값, 주기·타임아웃을 요청합니다. 잠금 해제부터 버튼·열림·닫힘·재잠금까지 타임스탬프가 있는 송수신 로그를 함께 대조합니다.

ICD 부록 D의 CAN 번호와 바이트 배치는 도어 업체 확인을 위한 제안이며 체크섬 알고리즘도 미정입니다. 사양 확정 후 DCU 시험대에서 정상 개폐, 명령 거절·무응답, 접수 후 아직 움직이는 상태, 통신 단절·복구를 각각 확인합니다. GUI가 표시한 완료 시각을 실제 도어 피드백과 대조합니다.

### 오린 인수 확인

타깃은 Jetson Orin Nano의 ARM64 Linux입니다. x86-64 WSL 실행 파일을 복사하면 아키텍처가 맞지 않습니다. 대상 JetPack/Ubuntu 환경에서 소스를 빌드하거나 같은 ABI로 크로스 빌드한 뒤 아래를 확인합니다. `can_veh`는 ICD 예시 이름이므로 실제 장비의 섀시 채널 이름을 사용합니다.

```bash
uname -m
file src/build/can/nt1-can-publish src/build/can/nt1-can-decode src/build/can/nt1-x3-veh-status
ldd src/build/can/nt1-can-decode
command -v mosquitto_pub candump
ip -details link show can_veh
```

장비와 ELF의 아키텍처가 `aarch64`/`ARM aarch64`인지, `ldd`에 `not found`가 없는지, 승인된 비트레이트와 `LISTEN-ONLY` 설정이 적용됐는지 확인합니다. 앱의 `--live`는 이미 설정된 인터페이스에서 프레임을 읽습니다. Linux 인터페이스의 수신 전용 설정은 장비 설치 단계에서 별도로 확인해야 합니다. 실제 차량의 도어 개폐, CAN 배선 및 버스 속도 확정은 이 가상차량 시험 범위 밖입니다.

현장 인터페이스와 DBC를 확인한 뒤 시험 브로커에서 실시간 섀시 값만 관찰하려면, 6절과 같은 인증 환경을 설정하고 재생 송신기를 중지한 뒤 아래처럼 실행합니다. 맥북 구독 토픽은 `nt1/lab-full/sim-01/veh/status`입니다. 유효한 속도·방향지시등이 계속 들어오면 주행 중 약 1초, 속도 0일 때 약 5초마다, 방향지시등 변경 시 즉시 상태를 보냅니다. 입력이 끊기면 새 상태도 멈추므로 보관된 마지막 값을 실시간 수신으로 해석하지 않습니다.

```bash
# 오린의 게이트웨이 저장소 루트. DBC와 인터페이스를 현장값으로 교체합니다.
src/build/can/nt1-can-publish /path/to/vehicle.dbc can_veh \
  --site lab-full --vehicle sim-01 --sample-veh-status --live
```

**검증 기록 · 2026-12-02.** Ubuntu 22.04/WSL의 로컬 시험 브로커에서 mTLS를 사용해 GUI·Edge 도어 왕복과 CAN 수신을 확인했습니다. 시험 시각의 메시지 ID와 페이로드는 [MQTT 메시지 예시](MQTT-Output.txt)에 있습니다. 포트 연결 성공 여부와 별도로 GUI의 arm 접수, 버튼 개폐 이벤트, CAN 상태 4건·프레임 8건을 확인합니다. 맥북과 Windows 실물 두 대의 LAN, 오린 ARM64 실행, 실제 차량 신호 및 운영 인증서 인프라는 현장에서 점검합니다.
