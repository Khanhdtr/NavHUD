/* Kiem thu giao thuc tren may tinh: ghep goi, CRC, mat goi, qua han, bo dem anh. */
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "hud_proto.h"
#include "hud_model.h"

static int n_fail = 0, n_check = 0;
#define CHECK(c) do { n_check++; if (!(c)) { n_fail++; printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #c); } } while (0)

/* Gui ca ban tin qua tx -> rx, co the lam roi/hong goi thu k. */
static hud_rx_result_t pump(hud_tx_t *tx, hud_rx_t *rx, int drop_idx, int corrupt_idx, uint32_t now)
{
    uint8_t pkt[HUD_PKT_MAX];
    hud_rx_result_t last = HUD_RX_NONE;
    int idx = 0;
    uint8_t n;
    while ((n = hud_tx_peek(tx, pkt)) != 0) {
        hud_tx_advance(tx);
        if (idx == corrupt_idx) pkt[n - 1] ^= 0x55;
        if (idx != drop_idx) {
            hud_rx_result_t r = hud_rx_feed(rx, pkt, n, now);
            if (r != HUD_RX_NONE) last = r;
        }
        idx++;
    }
    return last;
}

static void test_crc(void)
{
    /* Gia tri chuan cua CRC-16/CCITT-FALSE cho "123456789" la 0x29B1 */
    CHECK(hud_crc16((const uint8_t *)"123456789", 9) == 0x29B1);
}

static void test_roundtrip_sizes(void)
{
    hud_tx_t tx; hud_rx_t rx;
    hud_tx_init(&tx); hud_rx_init(&rx);
    uint8_t p[HUD_TX_MAX_PAYLOAD];
    for (int i = 0; i < HUD_TX_MAX_PAYLOAD; i++) p[i] = (uint8_t)(i * 7 + 3);
    for (uint16_t len = 0; len <= HUD_TX_MAX_PAYLOAD; len++) {
        CHECK(hud_tx_begin(&tx, HUD_MSG_PING, p, len));
        CHECK(pump(&tx, &rx, -1, -1, 0) == HUD_RX_MSG);
        CHECK(hud_rx_type(&rx) == HUD_MSG_PING);
        CHECK(hud_rx_len(&rx) == len);
        CHECK(memcmp(hud_rx_payload(&rx), p, len) == 0);
        CHECK(!tx.busy);
    }
    CHECK(rx.n_ok == HUD_TX_MAX_PAYLOAD + 1);
    CHECK(hud_rx_errors(&rx) == 0);
}

/* Bo gui phia dien thoai mo phong: ban tin lon (anh 294 byte) */
static int phone_send(hud_rx_t *rx, uint8_t *seq, uint8_t type, const uint8_t *payload, uint16_t len,
                      int drop_idx, uint32_t now)
{
    static uint8_t m[HUD_MSG_HEADER + 400 + HUD_MSG_CRC];
    m[0] = type; m[1] = (uint8_t)len; m[2] = (uint8_t)(len >> 8);
    memcpy(m + 3, payload, len);
    uint16_t crc = hud_crc16(m, (uint16_t)(3 + len));
    m[3 + len] = (uint8_t)crc; m[4 + len] = (uint8_t)(crc >> 8);
    uint16_t total = (uint16_t)(len + 5), pos = 0;
    int idx = 0, res = HUD_RX_NONE;
    while (pos < total) {
        uint8_t pkt[HUD_PKT_MAX];
        uint16_t n = (uint16_t)(total - pos); if (n > HUD_PKT_DATA_MAX) n = HUD_PKT_DATA_MAX;
        pkt[0] = (uint8_t)((*seq & 0x7F) | (pos == 0 ? 0x80 : 0));
        memcpy(pkt + 1, m + pos, n);
        *seq = (uint8_t)((*seq + 1) & 0x7F);
        if (idx != drop_idx) {
            int r = hud_rx_feed(rx, pkt, (uint8_t)(n + 1), now);
            if (r != HUD_RX_NONE) res = r;
        }
        pos = (uint16_t)(pos + n); idx++;
    }
    return res;
}

static void test_big_message(void)
{
    hud_rx_t rx; hud_rx_init(&rx);
    uint8_t seq = 120;                         /* cho so thu tu quay vong qua 127 */
    uint8_t p[HUD_RX_MAX_PAYLOAD];
    for (int i = 0; i < HUD_RX_MAX_PAYLOAD; i++) p[i] = (uint8_t)(i ^ 0xA5);
    CHECK(phone_send(&rx, &seq, HUD_MSG_ICON, p, 294, -1, 0) == HUD_RX_MSG);
    CHECK(hud_rx_len(&rx) == 294);
    CHECK(memcmp(hud_rx_payload(&rx), p, 294) == 0);
    CHECK(phone_send(&rx, &seq, HUD_MSG_ICON, p, HUD_RX_MAX_PAYLOAD, -1, 0) == HUD_RX_MSG);
    /* qua co: bi tu choi, khong tran bo dem */
    static uint8_t big[400];
    CHECK(phone_send(&rx, &seq, HUD_MSG_ICON, big, HUD_RX_MAX_PAYLOAD + 1, -1, 0) != HUD_RX_MSG);
    CHECK(rx.n_err_len == 1);
    /* sau loi van nhan tiep binh thuong */
    CHECK(phone_send(&rx, &seq, HUD_MSG_PING, p, 5, -1, 0) == HUD_RX_MSG);
}

static void test_loss_and_recovery(void)
{
    hud_rx_t rx; hud_rx_init(&rx);
    uint8_t seq = 0;
    uint8_t p[100];
    for (int i = 0; i < 100; i++) p[i] = (uint8_t)i;
    /* 100 + 5 = 105 byte = 6 goi. Lam roi tung goi mot. */
    for (int drop = 0; drop < 6; drop++) {
        CHECK(phone_send(&rx, &seq, HUD_MSG_NAV, p, 100, drop, 0) != HUD_RX_MSG);
        CHECK(phone_send(&rx, &seq, HUD_MSG_NAV, p, 100, -1, 0) == HUD_RX_MSG);
        CHECK(memcmp(hud_rx_payload(&rx), p, 100) == 0);
    }
    CHECK(rx.n_ok == 6);
    CHECK(hud_rx_errors(&rx) >= 6);
}

static void test_corrupt(void)
{
    hud_tx_t tx; hud_rx_t rx;
    hud_tx_init(&tx); hud_rx_init(&rx);
    uint8_t p[40]; memset(p, 0x11, sizeof(p));
    for (int c = 0; c < 3; c++) {
        CHECK(hud_tx_begin(&tx, HUD_MSG_PING, p, sizeof(p)));
        hud_rx_result_t r = pump(&tx, &rx, -1, c, 0);
        CHECK(r != HUD_RX_MSG);
        /* goi dau bi hong byte cuoi khong dong vao LEN nen luon la loi CRC */
    }
    CHECK(rx.n_err_crc == 3);
    CHECK(hud_tx_begin(&tx, HUD_MSG_PING, p, sizeof(p)));
    CHECK(pump(&tx, &rx, -1, -1, 0) == HUD_RX_MSG);
}

static void test_timeout(void)
{
    hud_rx_t rx; hud_rx_init(&rx);
    uint8_t pkt[HUD_PKT_MAX] = { 0x80, HUD_MSG_NAV, 50, 0 };
    CHECK(hud_rx_feed(&rx, pkt, 20, 1000) == HUD_RX_NONE);
    CHECK(rx.in_msg);
    hud_rx_tick(&rx, 1000 + HUD_RX_TIMEOUT_MS);
    CHECK(rx.in_msg);
    hud_rx_tick(&rx, 1000 + HUD_RX_TIMEOUT_MS + 1);
    CHECK(!rx.in_msg);
    CHECK(rx.n_err_timeout == 1);
    /* dong ho quay vong 32 bit */
    CHECK(hud_rx_feed(&rx, pkt, 20, 0xFFFFFF00u) == HUD_RX_NONE);
    hud_rx_tick(&rx, 0x00000010u);
    CHECK(rx.in_msg);
    hud_rx_tick(&rx, 0xFFFFFF00u + HUD_RX_TIMEOUT_MS + 1);
    CHECK(!rx.in_msg);
}

static void test_garbage(void)
{
    /* Nap rac ngau nhien: khong duoc treo, khong duoc ghi tran. */
    struct { uint8_t guard_a[32]; hud_rx_t rx; uint8_t guard_b[32]; } s;
    memset(&s, 0xEE, sizeof(s));
    hud_rx_init(&s.rx);
    srand(12345);
    for (int i = 0; i < 2000000; i++) {
        uint8_t pkt[HUD_PKT_MAX + 4];
        uint8_t len = (uint8_t)(rand() % (HUD_PKT_MAX + 4));
        for (int k = 0; k < len; k++) pkt[k] = (uint8_t)rand();
        if (rand() % 4 == 0 && len > 3) { pkt[0] |= 0x80; pkt[2] = (uint8_t)(rand() % 64); pkt[3] = 0; }
        hud_rx_feed(&s.rx, pkt, len, (uint32_t)i);
        if (i % 97 == 0) hud_rx_tick(&s.rx, (uint32_t)i);
    }
    for (int k = 0; k < 32; k++) { CHECK(s.guard_a[k] == 0xEE); CHECK(s.guard_b[k] == 0xEE); }
    /* van nhan dung sau khi an rac */
    uint8_t seq = 0, p[10] = {1,2,3,4,5,6,7,8,9,10};
    CHECK(phone_send(&s.rx, &seq, HUD_MSG_PING, p, 10, -1, 0) == HUD_RX_MSG);
}

static uint16_t tlv_put(uint8_t *b, uint16_t pos, uint8_t tag, const char *s)
{
    uint8_t l = (uint8_t)strlen(s);
    b[pos] = tag; b[pos + 1] = l; memcpy(b + pos + 2, s, l);
    return (uint16_t)(pos + 2 + l);
}

static void test_model(void)
{
    static hud_model_t m;
    hud_model_init(&m);
    uint8_t b[200]; uint16_t n = 0;
    n = tlv_put(b, n, HUD_TAG_DIST, "450 m");
    n = tlv_put(b, n, HUD_TAG_ROAD, "Đ. Lê Văn Duyệt");
    n = tlv_put(b, n, HUD_TAG_DESC, "về hướng");
    n = tlv_put(b, n, HUD_TAG_ETE, "14 phút");
    n = tlv_put(b, n, HUD_TAG_TOTAL, "4,3 km");
    n = tlv_put(b, n, HUD_TAG_ETA, "11:46");
    b[n++] = HUD_TAG_ICON; b[n++] = 4; b[n++] = 0x78; b[n++] = 0x56; b[n++] = 0x34; b[n++] = 0x12;
    b[n++] = 99; b[n++] = 2; b[n++] = 1; b[n++] = 2;         /* tag la: bo qua */
    CHECK(hud_model_set_nav(&m, b, n));
    CHECK(!hud_model_set_nav(&m, b, n));                     /* y het: khong doi */
    CHECK(m.nav.active);
    CHECK(strcmp(m.nav.dist, "450 m") == 0);
    CHECK(strcmp(m.nav.road, "Đ. Lê Văn Duyệt") == 0);
    CHECK(strcmp(m.nav.eta, "11:46") == 0);
    CHECK(m.nav.has_icon && m.nav.icon_hash == 0x12345678u);
    CHECK(m.nav.speed == -1);
    CHECK(hud_model_set_speed(&m, 42) && m.nav.speed == 42);
    CHECK(!hud_model_set_speed(&m, 42));
    CHECK(hud_model_set_speed(&m, 0xFF) && m.nav.speed == -1);

    /* TLV cut ngang: khong doc ra ngoai */
    CHECK(hud_model_set_nav(&m, b, 9) || true);
    CHECK(strcmp(m.nav.road, "") == 0);

    /* chuoi qua dai bi cat dung ranh ky tu UTF-8 */
    char dst[8];
    const char *src = "Nguyễn Huệ";                          /* "ễ" dai 3 byte */
    hud_utf8_copy(dst, 8, (const uint8_t *)src, (uint16_t)strlen(src));
    CHECK(strcmp(dst, "Nguyễ") == 0);                        /* vua khit 7 byte */
    hud_utf8_copy(dst, 7, (const uint8_t *)src, (uint16_t)strlen(src));
    CHECK(strcmp(dst, "Nguy") == 0);                         /* khong vua -> bo ca ky tu */
    hud_utf8_copy(dst, 6, (const uint8_t *)src, (uint16_t)strlen(src));
    CHECK(strcmp(dst, "Nguy") == 0);
    hud_utf8_copy(dst, 1, (const uint8_t *)src, (uint16_t)strlen(src));
    CHECK(dst[0] == 0);

    hud_model_clear_nav(&m);
    CHECK(!m.nav.active && m.nav.dist[0] == 0);
}

static void test_icon_cache(void)
{
    static hud_model_t m;
    hud_model_init(&m);
    uint8_t p[6 + HUD_ICON_BYTES];
    for (uint32_t h = 1; h <= HUD_ICON_SLOTS; h++) {
        p[0] = (uint8_t)h; p[1] = p[2] = p[3] = 0; p[4] = HUD_ICON_W; p[5] = HUD_ICON_H;
        memset(p + 6, (int)h, HUD_ICON_BYTES);
        CHECK(hud_model_store_icon(&m, p, sizeof(p)));
    }
    for (uint32_t h = 1; h <= HUD_ICON_SLOTS; h++) CHECK(hud_model_find_icon(&m, h) != NULL);
    /* dung lai anh 1 -> anh 2 la cu nhat */
    CHECK(hud_model_find_icon(&m, 1) != NULL);
    p[0] = 50; memset(p + 6, 50, HUD_ICON_BYTES);
    CHECK(hud_model_store_icon(&m, p, sizeof(p)));
    CHECK(hud_model_find_icon(&m, 2) == NULL);
    CHECK(hud_model_find_icon(&m, 1) != NULL);
    const uint8_t *bits = hud_model_find_icon(&m, 50);
    CHECK(bits != NULL && bits[0] == 50 && bits[HUD_ICON_BYTES - 1] == 50);
    /* sai kich thuoc / sai do dai bi tu choi */
    p[4] = 32; CHECK(!hud_model_store_icon(&m, p, sizeof(p)));
    p[4] = HUD_ICON_W; CHECK(!hud_model_store_icon(&m, p, sizeof(p) - 1));
    CHECK(!hud_model_store_icon(&m, p, 3));
}

int main(void)
{
    test_crc();
    test_roundtrip_sizes();
    test_big_message();
    test_loss_and_recovery();
    test_corrupt();
    test_timeout();
    test_garbage();
    test_model();
    test_icon_cache();
    printf("%d kiem tra, %d loi\n", n_check, n_fail);
    return n_fail ? 1 : 0;
}
