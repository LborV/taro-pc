#!/usr/bin/env bash
# Build a sketch and flash it to the panel over Wi-Fi (taro_base HTTP OTA).
# usage: tools/ota.sh firmware/<sketch> [host]     (host default taro-pc.local)
set -euo pipefail
cd "$(dirname "$0")/.."
SK=${1:?sketch dir}; HOST=${2:-taro-pc.local}
KEY=$(sed -n 's/.*OTA_KEY "\(.*\)".*/\1/p' firmware/tarot_pc/ota_key.h)
BID="$(git rev-parse --short HEAD)$(git diff --quiet || echo +)-$(date +%H%M%S)"
arduino-cli compile -b esp32:esp32:esp32s3:PSRAM=opi --build-property "compiler.cpp.extra_flags=-DBUILD_ID=\"$BID\"" --output-dir "$SK/build" "$SK" | grep -E "Sketch uses|error" || true
BIN=$(ls "$SK"/build/*.ino.bin)
echo "uploading $BIN ($BID) -> $HOST"
curl -sS --fail -m 120 -H "X-Key: $KEY" -H "Content-Type: application/octet-stream" --data-binary @"$BIN" "http://$HOST/update"
for i in $(seq 1 30); do sleep 2; curl -sf -m 2 "http://$HOST/status" && exit 0; curl -sf -m 2 "http://$HOST/" && exit 0; done
echo "device did not come back" >&2; exit 1
