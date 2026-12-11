/* NavHUD - giao thuc truyen tin qua kenh BLE kieu cong noi tiep (20 byte/goi).
 *
 * Goi (1..20 byte):  [hdr][data...]
 *     hdr bit7     : START - goi dau cua mot ban tin
 *     hdr bit6..0  : so thu tu goi, tang 1 moi goi (mod 128)
 * Ban tin (ghep tu data cua cac goi):
 *     TYPE(1) LEN(2, little endian) PAYLOAD(LEN) CRC16(2, little endian)
 *     CRC16-CCITT-FALSE (poly 0x1021, init 0xFFFF) tinh tren TYPE..PAYLOAD
 */
#ifndef HUD_PROTO_H
#define HUD_PROTO_H

#include <stdint.h>
#include <stdbool.h>
#include "hud_config.h"

/* Dien thoai -> HUD */
#define HUD_MSG_PING          0x01  /* payload tuy y, HUD tra lai PONG cung payload */
#define HUD_MSG_HELLO_REQ     0x02
#define HUD_MSG_NAV           0x10  /* TLV: xem HUD_TAG_* */
#define HUD_MSG_NAV_CLEAR     0x11
#define HUD_MSG_SPEED         0x12  /* u8 km/h, 0xFF = khong biet */
#define HUD_MSG_ICON          0x20  /* hash u32, w u8, h u8, bits (1bpp, MSB truoc, theo hang) */
#define HUD_MSG_DISPLAY_TEST  0x30  /* u8 mode */
#define HUD_MSG_SETTINGS      0x31  /* u8 contrast */

/* HUD -> dien thoai */
#define HUD_MSG_PONG          0x81
#define HUD_MSG_HELLO         0x82
#define HUD_MSG_ICON_REQ      0x90  /* hash u32 */
#define HUD_MSG_TEST_RESULT   0xA0  /* mode u8, frames u16, elapsed_ms u16 */

/* TLV trong HUD_MSG_NAV: tag(1) len(1) value(len) */
#define HUD_TAG_DIST          1
#define HUD_TAG_ROAD          2
#define HUD_TAG_DESC          3
#define HUD_TAG_ETE           4
#define HUD_TAG_TOTAL         5
#define HUD_TAG_ETA           6
#define HUD_TAG_ICON          7     /* hash u32 */

#define HUD_HDR_START         0x80
#define HUD_HDR_SEQ_MASK      0x7F
#define HUD_MSG_HEADER        3
#define HUD_MSG_CRC           2

typedef enum { HUD_RX_NONE = 0, HUD_RX_MSG, HUD_RX_ERR } hud_rx_result_t;

typedef struct {
    uint8_t  buf[HUD_MSG_HEADER + HUD_RX_MAX_PAYLOAD + HUD_MSG_CRC];
    uint16_t pos;
    uint16_t need;      /* 0 = chua biet do dai */
    uint8_t  next_seq;
    bool     in_msg;
    uint32_t last_ms;
    /* thong ke */
    uint16_t n_ok, n_err_seq, n_err_crc, n_err_len, n_err_timeout, n_err_orphan;
} hud_rx_t;

typedef struct {
    uint8_t  buf[HUD_MSG_HEADER + HUD_TX_MAX_PAYLOAD + HUD_MSG_CRC];
    uint16_t len;
    uint16_t pos;
    uint8_t  seq;
    bool     busy;
} hud_tx_t;

uint16_t hud_crc16(const uint8_t *data, uint16_t len);

void            hud_rx_init(hud_rx_t *rx);
void            hud_rx_reset(hud_rx_t *rx);
/* Nap mot goi. Tra ve HUD_RX_MSG khi du mot ban tin hop le:
 * type = hud_rx_type(), payload = hud_rx_payload(), do dai = hud_rx_len(). */
hud_rx_result_t hud_rx_feed(hud_rx_t *rx, const uint8_t *pkt, uint8_t len, uint32_t now_ms);
void            hud_rx_tick(hud_rx_t *rx, uint32_t now_ms);
uint16_t        hud_rx_errors(const hud_rx_t *rx);

static inline uint8_t        hud_rx_type(const hud_rx_t *rx)    { return rx->buf[0]; }
static inline const uint8_t *hud_rx_payload(const hud_rx_t *rx) { return rx->buf + HUD_MSG_HEADER; }
static inline uint16_t       hud_rx_len(const hud_rx_t *rx)     { return (uint16_t)(rx->buf[1] | (rx->buf[2] << 8)); }

void    hud_tx_init(hud_tx_t *tx);
void    hud_tx_reset(hud_tx_t *tx);
bool    hud_tx_begin(hud_tx_t *tx, uint8_t type, const uint8_t *payload, uint16_t len);
/* Lay goi ke tiep (khong tien con tro). Tra ve do dai goi, 0 neu het. */
uint8_t hud_tx_peek(const hud_tx_t *tx, uint8_t out[HUD_PKT_MAX]);
/* Goi sau khi goi vua peek da duoc gui thanh cong. */
void    hud_tx_advance(hud_tx_t *tx);

#endif
