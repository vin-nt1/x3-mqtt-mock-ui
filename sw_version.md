# 소프트웨어 버전

## 2026.11.27

브라우저 GUI와 FMS의 첫 저장소 분리 배포본입니다. 기존 소프트웨어 릴리스 번호가 없어 인수인계 기준일을 버전 식별자로 사용합니다. GUI와 게이트웨이의 대응 버전은 모두 `2026.11.27`입니다.

- **소스 기준** — 인수인계 Git 번들 커밋 `36c79793c4c4c88d3f0be0606fcebe88943f649e`의 `nt1-door-gui/`와 회귀 검사. 초기 개발 기준은 `c71ad1f`입니다.
- **포함 기능** — 손님·관리자·현장 버튼 조작, 도어 이력, 13개 시험 조건 편집, Edge 적용값 표시, 정상 연결에서 약 1초 간격 자동 조회. 로컬 모드와 MQTT 모드를 지원합니다.
- **빌드와 라이브러리** — C++17. 저장소 분리 시 JsonCpp 1.9.5를 공식 태그 1.9.5의 커밋 `5defb4ed1a4293b8e2bf641e16b156fb9de498cc`의 `amalgamate.py`로 묶어 `lib/jsoncpp/`에 포함했습니다. 기본 빌드는 이 소스를 사용합니다. [JsonCpp 1.9.5](https://github.com/open-source-parsers/jsoncpp/tree/1.9.5)
- **프로토콜 기준** — MQTT 5.0. `docs.pdf`는 별도 버전을 가진 제공 원문 *NT1 Edge MQTT Protocol — Door Control and Vehicle Status*, ICD 초안 rev 0.2입니다. [프로토콜 원문](docs.pdf)
- **검증 환경** — Ubuntu 22.04, WSL 2, x86_64. GUI HTTP 조작, 조건 경계값, 독립 Edge와의 상태 조회·현장 버튼 입력·연결 손실 처리를 확인했습니다. 로컬 인증 브로커(Mosquitto 2.0.11)에서도 GUI와 Edge를 연결해 버튼 허가, FIFO 현장 개폐, 관리자 원격 조작과 상태 회신을 확인했습니다. 실차 CAN·DCU 구동, Orin ARM64 배포, 현장 LTE 경로는 별도 검증 대상입니다.
