#!/bin/sh
# Puts the page that loads a board from the browser into one folder.   sh build.sh BUILD_DIR ESP_WEB_TOOLS_DIR OUT_DIR
# BUILD_DIR is what arduino-cli made (--build-path), ESP_WEB_TOOLS_DIR the npm package esp-web-tools. Build the pictures with SAMPLE=1 first.
set -e
S="$(cd "$(dirname "$0")" && pwd)"; B="$1"; W="$2"; O="$3"; V="${VERSION:-test}"; R="${REPO:-https://github.com/niviandbeyond/tinyou}"
mkdir -p "$O/tools"
for p in bootloader partitions; do cp "$B/Tinyou.ino.$p.bin" "$O/$p.bin"; done
cp "$B/Tinyou.ino.bin" "$O/tinyou.bin"
cp "$W"/dist/web/*.js "$W/LICENSE" "$O/tools/"; cp "$S/../cloud/page/icon-192.png" "$O/icon.png"
sed "s|@VERSION@|$V|g;s|@REPO@|$R|g" "$S/index.html" > "$O/index.html"
# In parts, so that an update leaves the phones, the Wi-Fi and the messages alone. Without boot_app0.bin: its place, 0xe000, belongs to what the board remembers (partitions.csv)
cat > "$O/manifest.json" <<J
{"name": "Tinyou", "version": "$V", "new_install_prompt_erase": true, "builds": [{"chipFamily": "ESP32", "parts": [
  {"path": "bootloader.bin", "offset": 4096}, {"path": "partitions.bin", "offset": 32768}, {"path": "tinyou.bin", "offset": 65536}]}]}
J
