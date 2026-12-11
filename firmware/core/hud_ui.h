/* NavHUD - ve noi dung len bo dem man hinh 128x64 (dung thu vien u8g2 chi de ve). */
#ifndef HUD_UI_H
#define HUD_UI_H

#include <stdint.h>
#include <stdbool.h>
#include "hud_model.h"

typedef enum {
    HUD_SCREEN_WAIT = 0,   /* chua ket noi dien thoai */
    HUD_SCREEN_IDLE,       /* da ket noi, chua chi duong */
    HUD_SCREEN_NAV,        /* dang chi duong */
    HUD_SCREEN_TEST        /* che do thu man hinh */
} hud_screen_t;

/* Che do thu man hinh (HUD_MSG_DISPLAY_TEST) */
#define HUD_TEST_OFF      0
#define HUD_TEST_ALL_ON   1   /* sang toan bo: tim diem chet */
#define HUD_TEST_RETAIN   2   /* o co dung yen 10 s roi sang toan bo 5 s: xem luu anh */
#define HUD_TEST_FRAME    3   /* khung vien + tam: xem lech cot, cat mep */
#define HUD_TEST_FONT     4   /* mau chu tieng Viet, tu doi trang */
#define HUD_TEST_ANIM     5   /* chuyen dong + do toc do ve */
#define HUD_TEST_MAX      5

typedef struct {
    hud_screen_t     screen;
    const hud_nav_t *nav;
    const uint8_t   *icon;          /* HUD_ICON_BYTES hoac NULL */
    uint32_t         now_ms;
    uint32_t         screen_ms;     /* luc bat dau man hinh hien tai */
    uint32_t         road_ms;       /* luc ten duong doi lan cuoi */
    uint8_t          test_mode;
    uint16_t         test_frame;
    uint16_t         test_fps_x10;  /* ket qua do, 0 = chua co */
} hud_view_t;

void           hud_ui_init(void);
const uint8_t *hud_ui_fb(void);
/* Ve lai toan bo. Tra ve so ms den lan can ve lai tiep (cho chuyen dong), 0 = hinh tinh. */
uint16_t       hud_ui_render(const hud_view_t *v);

#endif
