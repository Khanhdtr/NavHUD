/* NavHUD - dieu khien man hinh OLED 128x64 dong SSD1306 / SH1106. */
#ifndef HUD_OLED_H
#define HUD_OLED_H

#include <stdint.h>
#include <stdbool.h>

/* Chon trong board_config.h hoac co bien dich:
 *   HUD_OLED_SH1106 = 1      : man 1.3 inch dung SH1106 (132 cot, lech 2)
 *   HUD_OLED_ROTATE_180 = 1  : xoay 180 do */
#ifndef HUD_OLED_SH1106
#define HUD_OLED_SH1106 0
#endif
#ifndef HUD_OLED_ROTATE_180
#define HUD_OLED_ROTATE_180 0
#endif

bool     hud_oled_init(void);                 /* gui cau hinh, bat man hinh */
bool     hud_oled_reconfig(void);             /* gui lai cau hinh, khong tat man hinh */
bool     hud_oled_ok(void);
void     hud_oled_set_contrast(uint8_t c);
void     hud_oled_set_power(bool on);
/* Day bo dem 1024 byte ra man hinh. Chi gui nhung trang (8 dong diem anh) co thay doi,
 * tru khi force_all. Tra ve false neu loi bus. */
bool     hud_oled_flush(const uint8_t *fb, bool force_all);
uint16_t hud_oled_errors(void);

#endif
