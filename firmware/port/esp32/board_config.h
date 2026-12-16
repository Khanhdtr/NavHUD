/* NavHUD - cau hinh theo mach that cho ESP32-WROOM-32. CHI CAN SUA FILE NAY khi doi cach dau day hoac doi module.
 *
 * Dau day (mach ESP32 DevKit 30 hoac 38 chan):
 *   OLED VCC -> 3V3     OLED GND -> GND
 *   OLED SCL -> GPIO22  OLED SDA -> GPIO21     (hai chan I2C mac dinh cua ESP32)
 */
#ifndef BOARD_CONFIG_H
#define BOARD_CONFIG_H

/* Chan I2C noi OLED (so GPIO) */
#define HUD_PIN_SCL            22
#define HUD_PIN_SDA            21

/* Dia chi I2C 7 bit cua OLED: 0x3C (pho bien) hoac 0x3D */
#define HUD_OLED_I2C_ADDR      0x3C

/* Dong chip dieu khien OLED: 0 = SSD1306 (man 0.96 inch), 1 = SH1106 (man 1.3 inch). */
#define HUD_OLED_SH1106        1

/* 1 = xoay hinh 180 do */
#define HUD_OLED_ROTATE_180    0

/* Den bao tren mach: so GPIO, hoac 0xFF neu khong dung. Sang khi dang ket noi.
 * Hau het mach DevKit co den xanh o GPIO2, sang khi muc cao. */
#define HUD_PIN_LED            2
#define HUD_LED_ACTIVE_LOW     0

#define HUD_DEVICE_NAME        "NavHUD"

#endif
