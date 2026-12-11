#!/bin/sh
# Fetch everything needed to build and test NavHUD into ./tools (about 1.5 GB, not kept in git):
#   - xPack GNU Arm Embedded GCC 12.3.1
#   - Nordic nRF5 SDK 12.3.0 (includes SoftDevice S130 v2.0.1)
#   - u8g2 (drawing code and the bdfconv font converter)
#   - Python venv with pyOCD, Pillow and intelhex
# Safe to run again: steps that are already done are skipped, interrupted downloads resume.
set -e

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
T="$ROOT/tools"
mkdir -p "$T/dl" "$T/fonts"
cd "$T"

GCC_VER=12.3.1-1.2
SDK_ZIP=nRF5_SDK_12.3.0_d7731ad
U8G2_REV=8d8be1800732fecaa37c0dd02774396ae18c4ec8

case "$(uname -s)-$(uname -m)" in
  Darwin-arm64)  PLAT=darwin-arm64 ;;
  Darwin-x86_64) PLAT=darwin-x64 ;;
  Linux-x86_64)  PLAT=linux-x64 ;;
  Linux-aarch64) PLAT=linux-arm64 ;;
  *) echo "Unsupported platform: $(uname -s)-$(uname -m)"; exit 1 ;;
esac

if [ ! -x "$T/xpack-arm-none-eabi-gcc-$GCC_VER/bin/arm-none-eabi-gcc" ]; then
  echo "== ARM GCC $GCC_VER ($PLAT)"
  curl -L -C - --retry 5 -o dl/gcc.tar.gz \
    "https://github.com/xpack-dev-tools/arm-none-eabi-gcc-xpack/releases/download/v$GCC_VER/xpack-arm-none-eabi-gcc-$GCC_VER-$PLAT.tar.gz"
  rm -rf "xpack-arm-none-eabi-gcc-$GCC_VER"
  tar xzf dl/gcc.tar.gz
fi

if [ ! -f "$T/nRF5_SDK_12.3.0/components/softdevice/s130/hex/s130_nrf51_2.0.1_softdevice.hex" ]; then
  echo "== nRF5 SDK 12.3.0"
  curl -L -C - --retry 5 -o dl/sdk.zip \
    "https://developer.nordicsemi.com/nRF5_SDK/nRF5_SDK_v12.x.x/$SDK_ZIP.zip"
  rm -rf "$SDK_ZIP" nRF5_SDK_12.3.0
  unzip -q dl/sdk.zip
  [ -d "$SDK_ZIP" ] && mv "$SDK_ZIP" nRF5_SDK_12.3.0
fi

if [ ! -f "$T/u8g2/csrc/u8g2.h" ]; then
  echo "== u8g2"
  rm -rf u8g2
  git clone --filter=blob:none --sparse https://github.com/olikraus/u8g2.git u8g2
  git -C u8g2 sparse-checkout set csrc tools/font/bdfconv
  git -C u8g2 checkout -q "$U8G2_REV"
fi

if [ ! -x "$T/fonts/bdfconv" ]; then
  echo "== bdfconv"
  cc -O2 -w -o fonts/bdfconv u8g2/tools/font/bdfconv/*.c
fi

if [ ! -x "$T/venv/bin/pyocd" ]; then
  echo "== Python tools"
  python3 -m venv venv
  ./venv/bin/pip install -q --upgrade pip
  ./venv/bin/pip install -q pyocd pillow intelhex
fi

echo "Tools ready in $T"
"$T/xpack-arm-none-eabi-gcc-$GCC_VER/bin/arm-none-eabi-gcc" --version | head -1
