#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")"
mode=${1:-mqtt}
case "$mode" in local|mqtt) ;; *) echo '사용법: bash src/gui.sh [mqtt|local]' >&2;exit 2;; esac
os=$(uname -s)
if [ "$os" = Darwin ] && ! command -v brew >/dev/null; then
  for b in /opt/homebrew/bin/brew /usr/local/bin/brew; do
    if [ -x "$b" ]; then eval "$("$b" shellenv)";break;fi
  done
fi
bash build.sh
if [ "$mode" = mqtt ]; then
  if ! command -v mosquitto_sub >/dev/null || ! command -v mosquitto_pub >/dev/null;then
    if [ "$os" = Darwin ];then brew install mosquitto;else echo 'Ubuntu: sudo apt install mosquitto-clients' >&2;exit 1;fi
  fi
  if [[ -z "${MQTT_HOST:-}" && "$os" = Darwin ]];then
    bash broker.sh --background
    iface=$(networksetup -listallhardwareports | awk '/Hardware Port: (Wi-Fi|AirPort)/ {getline; print $2; exit}')
    export MQTT_HOST=${NT1_BIND_IP:-$(ipconfig getifaddr "${iface:-en0}")}
  fi
  export MQTT_HOST=${MQTT_HOST:-127.0.0.1} MQTT_PORT=${MQTT_PORT:-18883} MQTT_USER=${MQTT_USER:-nt1test}
  if [[ -z "${MQTT_PASS:-}" && -z "${MQTT_CERT:-}" ]];then
    read -rsp "$MQTT_USER MQTT 비밀번호: " MQTT_PASS;echo;export MQTT_PASS
  fi
  echo "브로커 $MQTT_HOST:$MQTT_PORT · x3-mqtt-gateway의 Ubuntu Edge를 이 브로커에 연결하세요."
fi
exec ./nt1-gui "$mode"
