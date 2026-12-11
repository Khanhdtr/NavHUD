/* NavHUD - nhung ham ma moi nen tang (nRF51 that / gia lap tren may tinh) phai cung cap. */
#ifndef HUD_PORT_H
#define HUD_PORT_H

#include <stdint.h>
#include <stdbool.h>

/* Thoi gian tu luc khoi dong, mili giay, quay vong 32 bit. */
uint32_t hud_port_millis(void);

/* Gui mot goi (<= 20 byte) len dien thoai. false = hang doi day hoac chua ket noi, thu lai sau. */
bool hud_port_ble_send(const uint8_t *pkt, uint8_t len);

/* Ghi ra man hinh. ctrl = 0x00: lenh, 0x40: du lieu diem anh. false = loi bus. len <= 128. */
bool hud_port_oled_write(uint8_t ctrl, const uint8_t *data, uint16_t len);

/* Go ket bus I2C (9 xung clock + STOP) va khoi dong lai bo I2C. */
void hud_port_oled_bus_recover(void);

/* Ly do khoi dong lai gan nhat (HUD_RESET_*) va ma loi luu truoc khi reset (0 = khong co). */
uint8_t hud_port_reset_reason(void);
uint8_t hud_port_fault_code(void);

/* So byte ngan xep chua tung bi dung toi (0xFFFF = khong do duoc). */
uint16_t hud_port_stack_free(void);

#define HUD_RESET_POWER_ON   0x00
#define HUD_RESET_PIN        0x01
#define HUD_RESET_WATCHDOG   0x02
#define HUD_RESET_SOFT       0x04
#define HUD_RESET_LOCKUP     0x08
#define HUD_RESET_OTHER      0x80

#define HUD_FAULT_NONE       0
#define HUD_FAULT_APP_ERROR  1   /* thu vien Nordic bao loi */
#define HUD_FAULT_HARDFAULT  2
#define HUD_FAULT_SD_ASSERT  3   /* SoftDevice bao loi */

#endif
