/* NavHUD - cau hinh theo mach that. CHI CAN SUA FILE NAY khi doi cach dau day hoac doi module.
 *
 * Dau day:
 *   OLED VCC -> 3.3 V     OLED GND -> GND
 *   OLED SCL -> chan HUD_PIN_SCL      OLED SDA -> chan HUD_PIN_SDA
 *   (module OLED thuong da co dien tro keo len; firmware van bat them keo len trong chip)
 */
#ifndef BOARD_CONFIG_H
#define BOARD_CONFIG_H

/* Chan I2C noi OLED (so chan P0.xx) */
#define HUD_PIN_SCL            7
#define HUD_PIN_SDA            30

/* Dia chi I2C 7 bit cua OLED: 0x3C (pho bien) hoac 0x3D */
#define HUD_OLED_I2C_ADDR      0x3C

/* Dong chip dieu khien OLED: 0 = SSD1306 (man 0.96 inch), 1 = SH1106 (man 1.3 inch).
 * Dau hieu chon sai: hinh lech 2 cot va co mot soc rac o mep (xem che do thu "khung vien"). */
#define HUD_OLED_SH1106        1

/* 1 = xoay hinh 180 do */
#define HUD_OLED_ROTATE_180    0

/* Thach anh 32.768 kHz: 1 = module co han san, 0 = khong co (dung dao dong RC trong chip, luon chay duoc) */
#define HUD_LFCLK_XTAL         0

/* Thach anh chinh: 0 = 16 MHz (pho bien), 1 = 32 MHz.
 * Dau hieu chon sai: nap xong khong thay thiet bi phat Bluetooth. */
#define HUD_HFXO_32MHZ         0

/* Den bao (tuy chon): so chan, hoac 0xFF neu khong dung. Sang khi dang ket noi. */
#define HUD_PIN_LED            0xFF
#define HUD_LED_ACTIVE_LOW     1

#define HUD_DEVICE_NAME        "NavHUD"

#endif
