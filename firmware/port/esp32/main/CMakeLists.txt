# Phan loi (giao thuc, du lieu, ve man hinh) dung chung voi ban nRF51 va bo gia lap tren may tinh.
set(FW ${CMAKE_CURRENT_LIST_DIR}/../../..)
set(CORE ${FW}/core)
set(U8G2 ${FW}/../tools/u8g2/csrc)

set(U8G2_SRC
    u8g2_setup.c u8g2_buffer.c u8g2_font.c u8g2_hvline.c u8g2_ll_hvline.c u8g2_intersection.c
    u8g2_box.c u8g2_bitmap.c u8g2_circle.c u8g2_kerning.c
    u8x8_setup.c u8x8_display.c u8x8_8x8.c u8x8_byte.c u8x8_cad.c u8x8_gpio.c u8x8_capture.c u8x8_u16toa.c)
list(TRANSFORM U8G2_SRC PREPEND ${U8G2}/)

idf_component_register(
    SRCS main.c
         ${CORE}/hud_proto.c ${CORE}/hud_model.c ${CORE}/hud_oled.c ${CORE}/hud_ui.c ${CORE}/hud_app.c ${CORE}/hud_fonts.c
         ${U8G2_SRC}
    INCLUDE_DIRS . .. ${CORE} ${U8G2}
    PRIV_REQUIRES bt nvs_flash driver esp_timer esp_system)

# board_config.h duoc nap vao moi tep, giong nhu ban nRF51
target_compile_options(${COMPONENT_LIB} PRIVATE -include board_config.h)
set_source_files_properties(${U8G2_SRC} PROPERTIES COMPILE_FLAGS "-w")
