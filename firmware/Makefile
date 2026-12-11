# NavHUD - ban dung tren may tinh (kiem thu + gia lap). Ban cho chip: port/nrf51/Makefile
TOOLS   := ../tools
U8G2    := $(TOOLS)/u8g2/csrc
BUILD   := build
CC      ?= cc
# Bo gia lap dung chung cau hinh mach voi ban cho chip (loai OLED, huong xoay)
CFLAGS  := -std=c99 -Wall -Wextra -O1 -g -Icore -I$(U8G2) -include port/nrf51/board_config.h $(EXTRA)
SAN     := -fsanitize=address,undefined

CORE := core/hud_proto.c core/hud_model.c core/hud_oled.c core/hud_ui.c core/hud_app.c core/hud_fonts.c
# Chi lay phan ve cua u8g2, khong lay driver man hinh va bo font co san
U8G2_SRC := $(addprefix $(U8G2)/, u8g2_setup.c u8g2_buffer.c u8g2_font.c u8g2_hvline.c u8g2_ll_hvline.c \
            u8g2_intersection.c u8g2_box.c u8g2_bitmap.c u8x8_setup.c u8x8_display.c u8x8_8x8.c \
            u8x8_byte.c u8x8_cad.c u8x8_gpio.c u8g2_circle.c u8g2_kerning.c u8x8_capture.c u8x8_u16toa.c)

all: test hudsim

$(BUILD):
	mkdir -p $(BUILD)

$(BUILD)/test_proto: tests/test_proto.c core/hud_proto.c core/hud_model.c core/*.h | $(BUILD)
	$(CC) $(CFLAGS) -Werror $(SAN) tests/test_proto.c core/hud_proto.c core/hud_model.c -o $@

$(BUILD)/hudsim: port/host/hudsim.c $(CORE) core/*.h port/nrf51/board_config.h | $(BUILD)
	$(CC) $(CFLAGS) $(SAN) -w -c $(U8G2_SRC) && mkdir -p $(BUILD)/u8g2 && mv u8*.o $(BUILD)/u8g2/
	$(CC) $(CFLAGS) -Werror $(SAN) port/host/hudsim.c $(CORE) $(BUILD)/u8g2/*.o -o $@

hudsim: $(BUILD)/hudsim

test: $(BUILD)/test_proto
	$(BUILD)/test_proto

# Kiem thu toan bo firmware tren bo gia lap (18 kich ban cho ca 5 giai doan)
simtest: $(BUILD)/hudsim
	$(TOOLS)/venv/bin/python sim/test_sim.py

# Xuat anh cac man hinh ra build/screens/
screens: $(BUILD)/hudsim
	$(TOOLS)/venv/bin/python sim/demo_screens.py

# Ban cho chip nRF51822
nrf51:
	$(MAKE) -C port/nrf51

check: test simtest nrf51

clean:
	rm -rf $(BUILD)
	$(MAKE) -C port/nrf51 clean

.PHONY: all test hudsim simtest screens nrf51 check clean
