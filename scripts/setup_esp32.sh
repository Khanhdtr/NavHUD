#!/bin/sh
# Fetch the ESP32 toolchain into ./tools (about 2 GB, not kept in git). Only needed for the ESP32-WROOM-32 build.
#   - ESP-IDF 5.3.2 (includes the NimBLE Bluetooth stack)
#   - Xtensa GNU compiler, esptool, cmake and ninja through ESP-IDF's own installer
# Safe to run again: steps that are already done are skipped.
set -e

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
cd "$ROOT/tools" 2>/dev/null || { mkdir -p "$ROOT/tools" && cd "$ROOT/tools"; }
export IDF_TOOLS_PATH="$PWD/.espressif"

if [ ! -f esp-idf/export.sh ]; then
  echo "== ESP-IDF v5.3.2"
  rm -rf esp-idf
  git clone --depth 1 --branch v5.3.2 --recursive --shallow-submodules https://github.com/espressif/esp-idf.git esp-idf
fi

echo "== ESP32 toolchain"
(cd esp-idf && ./install.sh esp32)
echo "ESP32 tools ready in $PWD"
