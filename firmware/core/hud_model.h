/* NavHUD - trang thai chi duong va bo dem anh mui ten. */
#ifndef HUD_MODEL_H
#define HUD_MODEL_H

#include <stdint.h>
#include <stdbool.h>
#include "hud_config.h"

typedef struct {
    bool     active;                 /* dang co chi duong */
    char     dist[HUD_STR_DIST];     /* "450 m" */
    char     road[HUD_STR_ROAD];     /* "Le Van Duyet" (UTF-8) */
    char     desc[HUD_STR_DESC];     /* "ve huong" */
    char     ete[HUD_STR_ETE];       /* "14 phut" */
    char     total[HUD_STR_TOTAL];   /* "4,3 km" */
    char     eta[HUD_STR_ETA];       /* "11:46" */
    bool     has_icon;
    uint32_t icon_hash;
    int16_t  speed;                  /* km/h, -1 = khong biet */
} hud_nav_t;

typedef struct {
    hud_nav_t nav;
    struct {
        bool     used;
        uint32_t hash;
        uint16_t stamp;              /* de chon o cu nhat khi day */
        uint8_t  bits[HUD_ICON_BYTES];
    } icon[HUD_ICON_SLOTS];
    uint16_t stamp;
} hud_model_t;

void hud_model_init(hud_model_t *m);
void hud_model_clear_nav(hud_model_t *m);
/* Doc TLV cua HUD_MSG_NAV. Tra ve true neu co thay doi. */
bool hud_model_set_nav(hud_model_t *m, const uint8_t *tlv, uint16_t len);
bool hud_model_set_speed(hud_model_t *m, uint8_t kmh);
/* Luu anh. payload = hash u32 | w | h | bits. Tra ve true neu luu duoc. */
bool hud_model_store_icon(hud_model_t *m, const uint8_t *payload, uint16_t len);
/* Tra ve con tro bits (HUD_ICON_BYTES) hoac NULL neu chua co. */
const uint8_t *hud_model_find_icon(hud_model_t *m, uint32_t hash);

/* Chep chuoi UTF-8, cat dung ranh ky tu, luon ket thuc bang 0. */
void hud_utf8_copy(char *dst, uint16_t dst_size, const uint8_t *src, uint16_t src_len);

#endif
