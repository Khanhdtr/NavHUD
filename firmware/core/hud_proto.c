#include <string.h>
#include "hud_proto.h"

uint16_t hud_crc16(const uint8_t *data, uint16_t len)
{
    uint16_t crc = 0xFFFF;
    while (len--) {
        crc ^= (uint16_t)(*data++) << 8;
        for (uint8_t i = 0; i < 8; i++)
            crc = (crc & 0x8000) ? (uint16_t)((crc << 1) ^ 0x1021) : (uint16_t)(crc << 1);
    }
    return crc;
}

/* ------------------------------------------------------------------ RX */

void hud_rx_init(hud_rx_t *rx)
{
    memset(rx, 0, sizeof(*rx));
}

void hud_rx_reset(hud_rx_t *rx)
{
    rx->in_msg = false;
    rx->pos = 0;
    rx->need = 0;
}

hud_rx_result_t hud_rx_feed(hud_rx_t *rx, const uint8_t *pkt, uint8_t len, uint32_t now_ms)
{
    if (len < 2 || len > HUD_PKT_MAX)
        return HUD_RX_NONE;                 /* goi rong hoac sai co: bo qua */

    uint8_t hdr = pkt[0];
    uint8_t seq = hdr & HUD_HDR_SEQ_MASK;

    if (hdr & HUD_HDR_START) {
        /* Goi dau: neu ban tin truoc con do dang thi coi nhu mat. */
        if (rx->in_msg) rx->n_err_seq++;
        rx->in_msg = true;
        rx->pos = 0;
        rx->need = 0;
    } else {
        if (!rx->in_msg) {                  /* goi giua khong co goi dau */
            rx->n_err_orphan++;
            return HUD_RX_ERR;
        }
        if (seq != rx->next_seq) {          /* mat goi */
            rx->n_err_seq++;
            hud_rx_reset(rx);
            return HUD_RX_ERR;
        }
    }
    rx->next_seq = (uint8_t)((seq + 1) & HUD_HDR_SEQ_MASK);
    rx->last_ms = now_ms;

    uint8_t n = (uint8_t)(len - 1);
    if ((uint32_t)rx->pos + n > sizeof(rx->buf)) {
        rx->n_err_len++;
        hud_rx_reset(rx);
        return HUD_RX_ERR;
    }
    memcpy(rx->buf + rx->pos, pkt + 1, n);
    rx->pos = (uint16_t)(rx->pos + n);

    if (rx->need == 0 && rx->pos >= HUD_MSG_HEADER) {
        uint16_t plen = hud_rx_len(rx);
        if (plen > HUD_RX_MAX_PAYLOAD) {
            rx->n_err_len++;
            hud_rx_reset(rx);
            return HUD_RX_ERR;
        }
        rx->need = (uint16_t)(HUD_MSG_HEADER + plen + HUD_MSG_CRC);
    }

    if (rx->need != 0 && rx->pos >= rx->need) {
        uint16_t body = (uint16_t)(rx->need - HUD_MSG_CRC);
        uint16_t got  = (uint16_t)(rx->buf[body] | (rx->buf[body + 1] << 8));
        bool ok = (rx->pos == rx->need) && (hud_crc16(rx->buf, body) == got);
        rx->in_msg = false;
        rx->pos = 0;
        rx->need = 0;
        if (!ok) {
            rx->n_err_crc++;
            return HUD_RX_ERR;
        }
        rx->n_ok++;
        return HUD_RX_MSG;
    }
    return HUD_RX_NONE;
}

void hud_rx_tick(hud_rx_t *rx, uint32_t now_ms)
{
    if (rx->in_msg && (uint32_t)(now_ms - rx->last_ms) > HUD_RX_TIMEOUT_MS) {
        rx->n_err_timeout++;
        hud_rx_reset(rx);
    }
}

uint16_t hud_rx_errors(const hud_rx_t *rx)
{
    uint32_t s = (uint32_t)rx->n_err_seq + rx->n_err_crc + rx->n_err_len
               + rx->n_err_timeout + rx->n_err_orphan;
    return (uint16_t)(s > 0xFFFF ? 0xFFFF : s);
}

/* ------------------------------------------------------------------ TX */

void hud_tx_init(hud_tx_t *tx)
{
    memset(tx, 0, sizeof(*tx));
}

void hud_tx_reset(hud_tx_t *tx)
{
    tx->busy = false;
    tx->len = 0;
    tx->pos = 0;
}

bool hud_tx_begin(hud_tx_t *tx, uint8_t type, const uint8_t *payload, uint16_t len)
{
    if (tx->busy || len > HUD_TX_MAX_PAYLOAD)
        return false;
    tx->buf[0] = type;
    tx->buf[1] = (uint8_t)(len & 0xFF);
    tx->buf[2] = (uint8_t)(len >> 8);
    if (len) memcpy(tx->buf + HUD_MSG_HEADER, payload, len);
    uint16_t body = (uint16_t)(HUD_MSG_HEADER + len);
    uint16_t crc = hud_crc16(tx->buf, body);
    tx->buf[body]     = (uint8_t)(crc & 0xFF);
    tx->buf[body + 1] = (uint8_t)(crc >> 8);
    tx->len = (uint16_t)(body + HUD_MSG_CRC);
    tx->pos = 0;
    tx->busy = true;
    return true;
}

uint8_t hud_tx_peek(const hud_tx_t *tx, uint8_t out[HUD_PKT_MAX])
{
    if (!tx->busy || tx->pos >= tx->len)
        return 0;
    uint16_t left = (uint16_t)(tx->len - tx->pos);
    uint8_t n = (uint8_t)(left > HUD_PKT_DATA_MAX ? HUD_PKT_DATA_MAX : left);
    out[0] = (uint8_t)((tx->seq & HUD_HDR_SEQ_MASK) | (tx->pos == 0 ? HUD_HDR_START : 0));
    memcpy(out + 1, tx->buf + tx->pos, n);
    return (uint8_t)(n + 1);
}

void hud_tx_advance(hud_tx_t *tx)
{
    if (!tx->busy) return;
    uint16_t left = (uint16_t)(tx->len - tx->pos);
    uint16_t n = left > HUD_PKT_DATA_MAX ? HUD_PKT_DATA_MAX : left;
    tx->pos = (uint16_t)(tx->pos + n);
    tx->seq = (uint8_t)((tx->seq + 1) & HUD_HDR_SEQ_MASK);
    if (tx->pos >= tx->len)
        hud_tx_reset(tx);
}
