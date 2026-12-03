#!/usr/bin/env bash
# Mac test broker. Client certificates and the bench ACL are mandatory.
set -euo pipefail
dir="$HOME/.nt1-demo"
port=${MQTT_PORT:-8883}
ip=${NT1_BIND_IP:-}
if [[ -z "$ip" ]]; then
  iface=$(networksetup -listallhardwareports | awk '/Hardware Port: (Wi-Fi|AirPort)/ {getline; print $2; exit}')
  ip=$(ipconfig getifaddr "${iface:-en0}" || true)
fi
[[ -n "$ip" ]] || { echo 'Set NT1_BIND_IP to the Mac LAN address.' >&2; exit 1; }
printf 'Mac broker IP = %s    mTLS port = %s\n' "$ip" "$port"
umask 077
mkdir -p "$dir"
conf="$dir/mtls-broker.conf"
certs=${NT1_BROKER_CERT_DIR:-"$dir/broker-certs"}
for file in ca.crt broker.crt broker.key; do
  [[ -f "$certs/$file" && -r "$certs/$file" ]] || { echo "Missing broker certificate file: $certs/$file" >&2; exit 1; }
done
if [[ -s "$dir/mtls-broker.pid" ]]; then
  pid=$(cat "$dir/mtls-broker.pid")
  if [[ "$pid" =~ ^[0-9]+$ ]] && [[ "$(ps -p "$pid" -o command= || true)" == *"mosquitto -c $conf -v"* ]]; then
    if grep -Fxq "listener $port $ip" "$conf"; then echo 'Managed mTLS broker already running.'; exit 0; fi
    echo 'Stop the previous managed broker before changing its listener.' >&2; exit 1
  fi
fi
acl="$(cd "$(dirname "$0")" && pwd)/broker.acl"
cat > "$conf" <<EOF
listener $port $ip
cafile $certs/ca.crt
certfile $certs/broker.crt
keyfile $certs/broker.key
tls_version tlsv1.2
require_certificate true
use_identity_as_username true
allow_anonymous false
acl_file $acl
EOF
binary=$(command -v mosquitto || true)
if [[ -z "$binary" ]]; then binary="$(brew --prefix mosquitto)/sbin/mosquitto"; fi
if [[ "${1:-}" == --background ]]; then
  if nc -z -w 1 "$ip" "$port" 2>/dev/null; then
    echo 'Port is already in use. For an existing mTLS broker, set MQTT_HOST explicitly.' >&2; exit 1
  fi
  nohup "$binary" -c "$conf" -v >>"$dir/broker.log" 2>&1 </dev/null &
  pid=$!
  for _ in 1 2 3 4 5 6 7 8 9 10; do
    if nc -z -w 1 "$ip" "$port" 2>/dev/null; then
      printf '%s\n' "$pid" >"$dir/mtls-broker.pid"
      echo "Broker ready. Log: $dir/broker.log"; exit 0
    fi
    if ! kill -0 "$pid" 2>/dev/null; then break; fi
    sleep 0.2
  done
  tail -8 "$dir/broker.log" >&2;exit 1
fi
exec "$binary" -c "$conf" -v
