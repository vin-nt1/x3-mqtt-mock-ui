# Source from Bash. The certificate CN is the broker login.
cert_dir=${NT1_CERT_DIR:-"$HOME/.nt1-demo/certs"}
export MQTT_CA=${MQTT_CA:-"$cert_dir/ca.crt"} MQTT_CERT=${MQTT_CERT:-"$cert_dir/client.crt"} MQTT_KEY=${MQTT_KEY:-"$cert_dir/client.key"}
export MQTT_PORT=${MQTT_PORT:-8883}
for file in "$MQTT_CA" "$MQTT_CERT" "$MQTT_KEY"; do
  if [[ ! -f "$file" || ! -r "$file" ]]; then
    printf 'Missing or unreadable mTLS file: %s\n' "$file" >&2
    return 1
  fi
done
mqtt_args=(-V mqttv5 -h "${MQTT_HOST:-127.0.0.1}" -p "$MQTT_PORT" --cafile "$MQTT_CA" --cert "$MQTT_CERT" --key "$MQTT_KEY" --tls-version tlsv1.2)
