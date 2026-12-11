/* NavHUD - cau hinh chung cho phan loi (khong phu thuoc phan cung). */
#ifndef HUD_CONFIG_H
#define HUD_CONFIG_H

#define HUD_PROTO_VERSION      1
#define HUD_FW_MAJOR           0
#define HUD_FW_MINOR           1

/* BLE 4.0 tren nRF51/S130: ATT MTU co dinh 23 -> 20 byte du lieu moi goi. */
#define HUD_PKT_MAX            20
#define HUD_PKT_DATA_MAX       (HUD_PKT_MAX - 1)

#define HUD_RX_MAX_PAYLOAD     320   /* du cho anh 48x48 (294 byte) */
#define HUD_TX_MAX_PAYLOAD     64
#define HUD_RX_TIMEOUT_MS      2000  /* ban tin do dang qua han thi bo */

#define HUD_ICON_W             48
#define HUD_ICON_H             48
#define HUD_ICON_BYTES         (HUD_ICON_W / 8 * HUD_ICON_H)   /* 288 */
#define HUD_ICON_SLOTS         4

#define HUD_STR_DIST           16
#define HUD_STR_ROAD           64
#define HUD_STR_DESC           32
#define HUD_STR_ETE            16
#define HUD_STR_TOTAL          16
#define HUD_STR_ETA            8

#define HUD_DISPLAY_W          128
#define HUD_DISPLAY_H          64

/* ---- Man hinh ---- */
#define HUD_CONTRAST_DEFAULT   0xCF
#define HUD_CONTRAST_DIM       0x01
#define HUD_OLED_RETRY_MS      1000   /* thu khoi dong lai man hinh khi loi bus */
#define HUD_OLED_REFRESH_MS    5000   /* ve lai toan bo dinh ky de tu sua neu man hinh bi nhieu */
#define HUD_OLED_RECONFIG_MS   10000  /* gui lai cau hinh dinh ky (0 = tat) */
#define HUD_DIM_AFTER_MS       60000  /* man hinh cho: giam sang sau 60 s */
#define HUD_OFF_AFTER_MS       600000 /* chua ket noi 10 phut: tat man hinh */
#define HUD_SHIFT_PERIOD_MS    60000  /* dich diem anh chong luu anh */
#define HUD_SAVER_PERIOD_MS    8000   /* man hinh cho: doi vi tri chu */
#define HUD_PAGE_PERIOD_MS     4000   /* dong thong tin phu: doi trang */
#define HUD_MARQUEE_PAUSE_MS   1500
#define HUD_MARQUEE_PX_PER_S   30
#define HUD_ANIM_STEP_MS       50
#define HUD_TEST_TIMEOUT_MS    120000 /* tu thoat che do thu man hinh */
#define HUD_TEST_ANIM_FRAMES   100
#define HUD_ICON_REQ_RETRY_MS  2000

#endif
