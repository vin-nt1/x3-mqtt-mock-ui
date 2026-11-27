#!/usr/bin/env bash
set -euo pipefail
if [[ $# -gt 1 ]]; then echo 'Usage: bash src/tests/run.sh [gateway-directory]' >&2; exit 2; fi
if [[ $# -eq 1 ]]; then
  gateway=$(cd "$1/src" && pwd)
  bash "$gateway/build.sh"
  set -- "$gateway"
fi
cd "$(dirname "$0")/.."
bash build.sh
python3 tests/gui_checks.py "$@"
