#!/usr/bin/env bash
# Local Wi-Fi test listener. The same account survives terminal restarts.
set -euo pipefail
dir="$HOME/.nt1-demo"
port=${MQTT_PORT:-18883}
iface=$(networksetup -listallhardwareports | awk '/Hardware Port: (Wi-Fi|AirPort)/ {getline; print $2; exit}')
ip=${NT1_BIND_IP:-$(ipconfig getifaddr "${iface:-en0}" || true)}
if [[ -z "$ip" ]]; then echo 'Connect the Mac to Wi-Fi first.' >&2; exit 1; fi
printf 'Mac broker IP = %s    MQTT port = %s\n' "$ip" "$port"
if nc -z -G 1 "$ip" "$port" 2>/dev/null; then
  echo 'Listener already reachable. The FMS will verify MQTT login.'; exit 0
fi
umask 077
mkdir -p "$dir"
if [[ ! -s "$dir/passwords" ]]; then
  echo 'Create the local nt1test password; enter the same password on both machines.'
  mosquitto_passwd -c "$dir/passwords" nt1test
fi
printf 'listener %s %s\nallow_anonymous false\npassword_file %s/passwords\n' "$port" "$ip" "$dir" > "$dir/broker.conf"
binary="$(brew --prefix mosquitto)/sbin/mosquitto"
if [[ "${1:-}" == --background ]]; then
  nohup "$binary" -c "$dir/broker.conf" -v >>"$dir/broker.log" 2>&1 </dev/null &
  pid=$!
  for _ in 1 2 3 4 5 6 7 8 9 10; do
    if nc -z -G 1 "$ip" "$port" 2>/dev/null; then
      printf '%s\n' "$pid" >"$dir/broker.pid"
      echo "Broker ready. Log: $dir/broker.log"; exit 0
    fi
    if ! kill -0 "$pid" 2>/dev/null; then break; fi
    sleep 0.2
  done
  tail -8 "$dir/broker.log" >&2;exit 1
fi
exec "$binary" -c "$dir/broker.conf" -v
