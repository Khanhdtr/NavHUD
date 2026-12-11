/* NavHUD - logic chinh, khong phu thuoc phan cung.
 * Tat ca cac ham phai duoc goi tu cung mot ngu canh (vong lap chinh). */
#ifndef HUD_APP_H
#define HUD_APP_H

#include <stdint.h>
#include <stdbool.h>

void hud_app_init(void);
void hud_app_on_connect(void);
void hud_app_on_disconnect(void);
void hud_app_on_rx(const uint8_t *pkt, uint8_t len);   /* mot goi BLE tu dien thoai */
/* Goi lien tuc tu vong lap chinh. Tra ve true neu con viec can lam ngay (dung ngu). */
bool hud_app_tick(void);

/* Dung cho kiem thu */
typedef struct {
    bool     connected;
    uint8_t  screen;
    uint8_t  test_mode;
    bool     oled_ok;
    uint16_t rx_ok, rx_errors, oled_errors;
    uint8_t  flush_ms_max;
    uint32_t frames;
} hud_app_stats_t;
void hud_app_get_stats(hud_app_stats_t *s);

#endif
