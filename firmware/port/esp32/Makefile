# NavHUD - build va nap firmware cho ESP32-WROOM-32 (ESP-IDF 5.3)
#
#   make              build, ra build/navhud.bin
#   make flash        build roi nap qua cap USB (tu tim cong, hoac make flash PORT=/dev/cu.xxx)
#   make run          nap roi mo xem log luon
#   make monitor      xem log tu ESP32 qua cap USB (thoat: Ctrl+])
#   make info         doc loai chip, dung luong flash, dia chi MAC
#   make merged       tao build/navhud_full.bin: mot tep nap duoc tu dia chi 0
#   make erase        xoa trang flash
#   make clean
#
# Cac lenh lam viec voi thiet bi (info, flash, run, erase) tu dung sau 30 giay neu loi hoac khong co thiet bi.
# Doi thoi gian: make flash TIMEOUT=60. make monitor khong bi gioi han vi no chay cho den khi ban thoat.
# Lan dau tren may moi: ../../../scripts/setup_esp32.sh
TOOLS   := $(abspath ../../../tools)
export IDF_PATH       := $(TOOLS)/esp-idf
export IDF_TOOLS_PATH := $(TOOLS)/.espressif
IDF      = . $(IDF_PATH)/export.sh >/dev/null 2>&1 && idf.py
PORT    ?= $(firstword $(wildcard /dev/cu.usbserial* /dev/cu.SLAB_USBtoUART* /dev/cu.wchusbserial*))
PORTARG  = $(if $(PORT),-p $(PORT),)
TIMEOUT ?= 30
TO       = python3 -I ../../tools_py/with_timeout.py $(TIMEOUT) --
NODEV    = { echo "Khong thay cong USB cua ESP32. Cam cap (cap du lieu, khong phai cap chi sac) roi thu lai."; exit 1; }

all:
	$(IDF) build

run: flash monitor

# Build khong gioi han thoi gian (lan dau mat vai phut); chi buoc nap moi bi gioi han
flash: all
	@test -n "$(PORT)" || $(NODEV)
	$(TO) sh -c '$(IDF) $(PORTARG) flash'

monitor:
	@test -n "$(PORT)" || $(NODEV)
	$(IDF) $(PORTARG) monitor

info:
	@test -n "$(PORT)" || $(NODEV)
	$(TO) sh -c '. $(IDF_PATH)/export.sh >/dev/null 2>&1 && esptool.py --port $(PORT) chip_id && esptool.py --port $(PORT) flash_id'

merged:
	$(IDF) merge-bin -o navhud_full.bin

erase:
	@test -n "$(PORT)" || $(NODEV)
	$(TO) sh -c '$(IDF) $(PORTARG) erase-flash'

clean:
	rm -rf build sdkconfig

.PHONY: all run flash monitor info merged erase clean
