# NavHUD - bien dich firmware cho nRF51822 (nRF5 SDK 12.3 + SoftDevice S130 v2.0.1)
#
#   make            bien dich, ra build/navhud.hex va build/navhud_full.hex (da gop SoftDevice)
#   make flash      nap ban day du qua mach nap SWD bang pyOCD (CMSIS-DAP / ST-Link / J-Link)
#   make erase      xoa trang chip
#   make info       doc thong tin chip qua mach nap
#   make size       xem dung luong flash / RAM
#
# Cac lenh lam viec voi mach nap (flash, flash-app, erase, info) tu dung sau 30 giay neu loi hoac khong co mach nap.
# Doi thoi gian: make flash TIMEOUT=60
TOOLS    := $(abspath ../../../tools)
SDK      := $(TOOLS)/nRF5_SDK_12.3.0
U8G2     := $(TOOLS)/u8g2/csrc
GCC_BIN  := $(firstword $(wildcard $(TOOLS)/xpack-arm-none-eabi-gcc-*/bin))
PY       := $(TOOLS)/venv/bin/python
PYOCD    := $(TOOLS)/venv/bin/pyocd
CORE     := ../../core
BUILD    := build
NAME     := navhud
SOFTDEVICE := $(SDK)/components/softdevice/s130/hex/s130_nrf51_2.0.1_softdevice.hex
STACK_SIZE ?= 4096
TIMEOUT    ?= 30
TO          = $(PY) -I ../../tools_py/with_timeout.py $(TIMEOUT) --

CC      := $(GCC_BIN)/arm-none-eabi-gcc
OBJCOPY := $(GCC_BIN)/arm-none-eabi-objcopy
SIZE    := $(GCC_BIN)/arm-none-eabi-size
NM      := $(GCC_BIN)/arm-none-eabi-nm

APP_SRC := main.c \
  $(addprefix $(CORE)/, hud_proto.c hud_model.c hud_oled.c hud_ui.c hud_app.c hud_fonts.c)

U8G2_SRC := $(addprefix $(U8G2)/, u8g2_setup.c u8g2_buffer.c u8g2_font.c u8g2_hvline.c u8g2_ll_hvline.c \
  u8g2_intersection.c u8g2_box.c u8g2_bitmap.c u8g2_circle.c u8g2_kerning.c \
  u8x8_setup.c u8x8_display.c u8x8_8x8.c u8x8_byte.c u8x8_cad.c u8x8_gpio.c u8x8_capture.c u8x8_u16toa.c)

SDK_SRC := \
  $(SDK)/components/libraries/util/app_error.c \
  $(SDK)/components/libraries/util/app_util_platform.c \
  $(SDK)/components/libraries/util/nrf_assert.c \
  $(SDK)/components/libraries/timer/app_timer.c \
  $(SDK)/components/drivers_nrf/clock/nrf_drv_clock.c \
  $(SDK)/components/drivers_nrf/common/nrf_drv_common.c \
  $(SDK)/components/drivers_nrf/wdt/nrf_drv_wdt.c \
  $(SDK)/components/ble/common/ble_advdata.c \
  $(SDK)/components/ble/common/ble_conn_params.c \
  $(SDK)/components/ble/common/ble_srv_common.c \
  $(SDK)/components/ble/ble_services/ble_nus/ble_nus.c \
  $(SDK)/components/softdevice/common/softdevice_handler/softdevice_handler.c \
  $(SDK)/components/toolchain/system_nrf51.c

ASM_SRC := $(SDK)/components/toolchain/gcc/gcc_startup_nrf51.S

INC := . config $(CORE) $(U8G2)

# Thu muc cua SDK khai bao kieu "he thong" de canh bao trong ma Nordic khong chan viec bien dich
SDK_INC := \
  $(SDK)/components \
  $(SDK)/components/device \
  $(SDK)/components/toolchain \
  $(SDK)/components/toolchain/gcc \
  $(SDK)/components/toolchain/cmsis/include \
  $(SDK)/components/softdevice/s130/headers \
  $(SDK)/components/softdevice/s130/headers/nrf51 \
  $(SDK)/components/softdevice/common/softdevice_handler \
  $(SDK)/components/libraries/util \
  $(SDK)/components/libraries/timer \
  $(SDK)/components/libraries/log \
  $(SDK)/components/libraries/log/src \
  $(SDK)/components/libraries/experimental_section_vars \
  $(SDK)/components/drivers_nrf/hal \
  $(SDK)/components/drivers_nrf/common \
  $(SDK)/components/drivers_nrf/clock \
  $(SDK)/components/drivers_nrf/wdt \
  $(SDK)/components/drivers_nrf/delay \
  $(SDK)/components/ble/common \
  $(SDK)/components/ble/ble_services/ble_nus

DEFS := -DNRF51 -DNRF51822 -DS130 -DBLE_STACK_SUPPORT_REQD -DSOFTDEVICE_PRESENT \
        -DNRF_SD_BLE_API_VERSION=2 -DSWI_DISABLE0 -D__HEAP_SIZE=0 -D__STACK_SIZE=$(STACK_SIZE)

ARCH   := -mcpu=cortex-m0 -mthumb -mabi=aapcs -mfloat-abi=soft
CFLAGS := $(ARCH) -std=gnu99 -Os -g3 -ffunction-sections -fdata-sections -fno-strict-aliasing \
          -fno-builtin --short-enums -include board_config.h $(DEFS) $(addprefix -I,$(INC)) $(addprefix -isystem ,$(SDK_INC))
LDFLAGS := $(ARCH) -L$(SDK)/components/toolchain/gcc -Thud_nrf51.ld -Wl,--gc-sections \
           -Wl,-Map=$(BUILD)/$(NAME).map --specs=nano.specs -lc -lnosys

OBJ := $(addprefix $(BUILD)/app/,$(notdir $(APP_SRC:.c=.o))) \
       $(addprefix $(BUILD)/u8g2/,$(notdir $(U8G2_SRC:.c=.o))) \
       $(addprefix $(BUILD)/sdk/,$(notdir $(SDK_SRC:.c=.o))) \
       $(BUILD)/sdk/gcc_startup_nrf51.o

vpath %.c . $(CORE) $(U8G2) $(sort $(dir $(SDK_SRC)))

all: $(BUILD)/$(NAME)_full.hex size

$(BUILD)/app/%.o: %.c board_config.h config/sdk_config.h $(wildcard $(CORE)/*.h) | dirs
	@echo "  CC  $<"
	@$(CC) $(CFLAGS) -Wall -Wextra -Werror -c $< -o $@

$(BUILD)/u8g2/%.o: %.c | dirs
	@echo "  CC  $(notdir $<)"
	@$(CC) $(CFLAGS) -w -c $< -o $@

$(BUILD)/sdk/%.o: %.c config/sdk_config.h | dirs
	@echo "  CC  $(notdir $<)"
	@$(CC) $(CFLAGS) -Wall -c $< -o $@

$(BUILD)/sdk/gcc_startup_nrf51.o: $(ASM_SRC) | dirs
	@echo "  AS  $(notdir $<)"
	@$(CC) $(ARCH) -x assembler-with-cpp $(DEFS) -c $< -o $@

$(BUILD)/$(NAME).elf: $(OBJ) hud_nrf51.ld
	@echo "  LD  $@"
	@$(CC) $(OBJ) $(LDFLAGS) -o $@

$(BUILD)/$(NAME).hex: $(BUILD)/$(NAME).elf
	@$(OBJCOPY) -O ihex $< $@

# Gop SoftDevice + firmware thanh mot tep nap duy nhat
$(BUILD)/$(NAME)_full.hex: $(BUILD)/$(NAME).hex $(SOFTDEVICE)
	@$(PY) -I ../../tools_py/mergehex.py $(SOFTDEVICE) $< $@

size: $(BUILD)/$(NAME).elf
	@$(SIZE) $<
	@$(PY) -I ../../tools_py/memreport.py $(BUILD)/$(NAME).elf $(NM) $(SIZE)

dirs:
	@mkdir -p $(BUILD)/app $(BUILD)/u8g2 $(BUILD)/sdk

flash: $(BUILD)/$(NAME)_full.hex
	$(TO) $(PYOCD) flash -t nrf51 -e chip $<
	$(TO) $(PYOCD) reset -t nrf51

flash-app: $(BUILD)/$(NAME).hex
	$(TO) $(PYOCD) flash -t nrf51 -e sector $<
	$(TO) $(PYOCD) reset -t nrf51

erase:
	$(TO) $(PYOCD) erase -t nrf51 --chip

info:
	$(TO) $(PY) ../../tools_py/chipinfo.py

clean:
	rm -rf $(BUILD)

.PHONY: all size dirs flash flash-app erase info clean
