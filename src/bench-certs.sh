#!/usr/bin/env bash
# Bench PKI only. Generate device keys on their own device and transfer only CSRs.
set -euo pipefail
umask 077
usage() {
  echo "Usage: bash $0 init-ca DIR | request DIR CN | request-broker DIR CN | sign-client CA_DIR CN CSR OUT | sign-broker CA_DIR CN CSR OUT DNS:name_or_IP:address" >&2
  exit 2
}
[[ $# -ge 2 ]] || usage
op=$1; dir=$2
case "$op" in
  init-ca) [[ $# == 2 ]] || usage ;;
  request|request-broker) [[ $# == 3 ]] || usage ;;
  sign-client) [[ $# == 5 ]] || usage ;;
  sign-broker) [[ $# == 6 ]] && [[ "$6" =~ ^(DNS:[A-Za-z0-9.-]+|IP:[0-9.]+)$ ]] || usage ;;
  *) usage ;;
esac
if [[ $# -ge 3 ]] && [[ ! "$3" =~ ^[A-Za-z0-9][A-Za-z0-9.-]*$ ]]; then usage; fi
mkdir -p "$dir"
work=$(mktemp -d "$dir/.issuance.XXXXXXXX")
trap 'rm -rf "$work"' EXIT
case "$op" in
  init-ca)
    [[ ! -e "$dir/ca.key" && ! -e "$dir/ca.crt" ]] || { echo 'CA already exists' >&2; exit 1; }
    openssl req -x509 -newkey ec -pkeyopt ec_paramgen_curve:P-256 -nodes -days 3650 -sha256 \
      -subj '/CN=NT1 local bench CA' -addext 'basicConstraints=critical,CA:TRUE' \
      -addext 'keyUsage=critical,keyCertSign,cRLSign' -keyout "$work/ca.key" -out "$work/ca.crt"
    ln "$work/ca.key" "$dir/ca.key"; ln "$work/ca.crt" "$dir/ca.crt" ;;
  request|request-broker)
    role=client; [[ $op == request ]] || role=broker
    [[ ! -e "$dir/$role.key" && ! -e "$dir/$role.csr" ]] || { echo "Existing key or request in $dir" >&2; exit 1; }
    openssl req -new -newkey ec -pkeyopt ec_paramgen_curve:P-256 -nodes -sha256 -subj "/CN=$3" \
      -keyout "$work/$role.key" -out "$work/$role.csr"
    ln "$work/$role.key" "$dir/$role.key"; ln "$work/$role.csr" "$dir/$role.csr" ;;
  sign-client|sign-broker)
    [[ ! -e "$5" ]] || { echo "Output already exists: $5" >&2; exit 1; }
    subject=$(openssl req -in "$4" -verify -noout -subject -nameopt RFC2253)
    [[ "$subject" == "subject=CN=$3" ]] || { echo "CSR identity does not match $3" >&2; exit 1; }
    {
      echo 'basicConstraints=critical,CA:FALSE'
      echo 'keyUsage=critical,digitalSignature'
      if [[ $op == sign-broker ]]; then
        echo 'extendedKeyUsage=serverAuth'; echo "subjectAltName=$6"
      else
        echo 'extendedKeyUsage=clientAuth'
      fi
    } > "$work/profile"
    openssl x509 -req -in "$4" -CA "$dir/ca.crt" -CAkey "$dir/ca.key" -days 825 -sha256 \
      -set_serial "0x$(openssl rand -hex 16)" -extfile "$work/profile" -out "$work/cert"
    # Use noclobber even when the output directory is on a different filesystem.
    (set -C; cat "$work/cert" > "$5") ;;
esac
