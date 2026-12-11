#include <string.h>
#include "hud_app.h"
#include "hud_config.h"
#include "hud_proto.h"
#include "hud_model.h"
#include "hud_ui.h"
#include "hud_oled.h"
#include "hud_port.h"

static struct {
    hud_model_t model;
    hud_rx_t    rx;
    hud_tx_t    tx;

    bool        connected;
    uint32_t    boot_ms;

    /* man hinh */
    hud_screen_t screen;
    uint32_t    screen_ms;
    uint32_t    road_ms;
    uint16_t    road_sig;
    bool        dirty;
    bool        have_next;
    uint32_t    next_redraw_ms;
    uint32_t    oled_retry_ms;
    uint32_t    oled_refresh_ms;
    uint32_t    oled_reconfig_ms;
    uint8_t     contrast;
    uint8_t     flush_ms_max;
    uint32_t    frames;

    /* thu man hinh */
    uint8_t     test_mode;
    uint16_t    test_frame;
    uint16_t    test_fps_x10;
    uint32_t    test_ms;

    /* ban tin cho gui */
    bool        pend_pong, pend_hello, pend_icon_req, pend_test_result;
    uint8_t     pong_len;
    uint8_t     pong[HUD_TX_MAX_PAYLOAD];
    uint32_t    icon_req_hash;
    uint32_t    icon_req_ms;
    bool        icon_req_recent;
    uint8_t     test_result[5];
} a;

/* ------------------------------------------------------------ tien ich */

static void put16(uint8_t *p, uint16_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }
static void put32(uint8_t *p, uint32_t v) { put16(p, (uint16_t)v); put16(p + 2, (uint16_t)(v >> 16)); }

static uint16_t road_signature(void)
{
    uint16_t c = hud_crc16((const uint8_t *)a.model.nav.road, (uint16_t)strlen(a.model.nav.road));
    return (uint16_t)(c ^ hud_crc16((const uint8_t *)a.model.nav.desc, (uint16_t)strlen(a.model.nav.desc)));
}

static void want_icon(uint32_t now)
{
    if (!a.model.nav.active || !a.model.nav.has_icon) return;
    if (hud_model_find_icon(&a.model, a.model.nav.icon_hash)) return;
    uint32_t h = a.model.nav.icon_hash;
    if (a.icon_req_recent && a.icon_req_hash == h &&
        (uint32_t)(now - a.icon_req_ms) < HUD_ICON_REQ_RETRY_MS)
        return;                                    /* vua hoi roi, cho dien thoai tra loi */
    a.icon_req_hash = h;
    a.icon_req_ms = now;
    a.icon_req_recent = true;
    a.pend_icon_req = true;
}

static void set_test_mode(uint8_t mode, uint32_t now)
{
    if (mode > HUD_TEST_MAX) mode = HUD_TEST_OFF;
    a.test_mode = mode;
    a.test_frame = 0;
    a.test_fps_x10 = 0;
    a.test_ms = now;
    a.dirty = true;
}

/* ------------------------------------------------------------ nhan */

static void handle_message(uint32_t now)
{
    uint8_t        type = hud_rx_type(&a.rx);
    const uint8_t *p    = hud_rx_payload(&a.rx);
    uint16_t       len  = hud_rx_len(&a.rx);

    switch (type) {
    case HUD_MSG_PING:
        a.pong_len = (uint8_t)(len > HUD_TX_MAX_PAYLOAD ? HUD_TX_MAX_PAYLOAD : len);
        memcpy(a.pong, p, a.pong_len);
        a.pend_pong = true;
        break;

    case HUD_MSG_HELLO_REQ:
        a.pend_hello = true;
        break;

    case HUD_MSG_NAV:
        if (hud_model_set_nav(&a.model, p, len)) {
            uint16_t sig = road_signature();
            if (sig != a.road_sig) { a.road_sig = sig; a.road_ms = now; }
            a.dirty = true;
        }
        want_icon(now);
        break;

    case HUD_MSG_NAV_CLEAR:
        hud_model_clear_nav(&a.model);
        a.road_sig = 0;
        a.dirty = true;
        break;

    case HUD_MSG_SPEED:
        if (len >= 1 && hud_model_set_speed(&a.model, p[0])) a.dirty = true;
        break;

    case HUD_MSG_ICON:
        if (hud_model_store_icon(&a.model, p, len)) a.dirty = true;
        break;

    case HUD_MSG_DISPLAY_TEST:
        if (len >= 1) set_test_mode(p[0], now);
        break;

    case HUD_MSG_SETTINGS:
        if (len >= 1) { a.contrast = p[0]; a.dirty = true; }
        break;

    default:
        break;                                     /* loai la: bo qua */
    }
}

void hud_app_on_rx(const uint8_t *pkt, uint8_t len)
{
    uint32_t now = hud_port_millis();
    if (hud_rx_feed(&a.rx, pkt, len, now) == HUD_RX_MSG)
        handle_message(now);
}

/* ------------------------------------------------------------ gui */

static void build_hello(uint8_t *h, uint32_t now)
{
    h[0]  = HUD_PROTO_VERSION;
    h[1]  = HUD_FW_MAJOR;
    h[2]  = HUD_FW_MINOR;
    h[3]  = hud_port_reset_reason();
    h[4]  = hud_port_fault_code();
    h[5]  = HUD_ICON_W;
    h[6]  = HUD_ICON_H;
    h[7]  = HUD_ICON_SLOTS;
    put16(h + 8, HUD_RX_MAX_PAYLOAD);
    put32(h + 10, (uint32_t)(now - a.boot_ms) / 1000u);
    put16(h + 14, hud_rx_errors(&a.rx));
    put16(h + 16, hud_oled_errors());
    h[18] = a.flush_ms_max;
    h[19] = (uint8_t)(hud_oled_ok() ? 1 : 0);
    put16(h + 20, hud_port_stack_free());
}

/* Day goi dang do, roi nap ban tin cho ke tiep. Tra ve true neu con du lieu chua gui het. */
static bool pump_tx(uint32_t now)
{
    uint8_t pkt[HUD_PKT_MAX];
    if (!a.connected) return false;

    for (uint8_t guard = 0; guard < 16; guard++) {
        uint8_t n = hud_tx_peek(&a.tx, pkt);
        if (n) {
            if (!hud_port_ble_send(pkt, n)) return true;   /* hang doi BLE day: lan sau gui tiep */
            hud_tx_advance(&a.tx);
            continue;
        }
        if (a.pend_pong) {
            a.pend_pong = false;
            hud_tx_begin(&a.tx, HUD_MSG_PONG, a.pong, a.pong_len);
        } else if (a.pend_hello) {
            uint8_t h[22];
            a.pend_hello = false;
            build_hello(h, now);
            hud_tx_begin(&a.tx, HUD_MSG_HELLO, h, sizeof(h));
        } else if (a.pend_icon_req) {
            uint8_t h[4];
            a.pend_icon_req = false;
            put32(h, a.icon_req_hash);
            hud_tx_begin(&a.tx, HUD_MSG_ICON_REQ, h, sizeof(h));
        } else if (a.pend_test_result) {
            a.pend_test_result = false;
            hud_tx_begin(&a.tx, HUD_MSG_TEST_RESULT, a.test_result, sizeof(a.test_result));
        } else {
            return false;
        }
    }
    return true;
}

/* ------------------------------------------------------------ ket noi */

void hud_app_on_connect(void)
{
    a.connected = true;
    hud_rx_reset(&a.rx);
    hud_tx_reset(&a.tx);
    a.dirty = true;
}

void hud_app_on_disconnect(void)
{
    a.connected = false;
    hud_rx_reset(&a.rx);
    hud_tx_reset(&a.tx);
    a.pend_pong = a.pend_hello = a.pend_icon_req = a.pend_test_result = false;
    a.icon_req_recent = false;
    hud_model_clear_nav(&a.model);
    hud_model_set_speed(&a.model, 0xFF);
    a.road_sig = 0;
    a.test_mode = HUD_TEST_OFF;
    a.dirty = true;
}

/* ------------------------------------------------------------ man hinh */

static bool flush(bool force_all)
{
    uint32_t t0 = hud_port_millis();
    bool ok = hud_oled_flush(hud_ui_fb(), force_all);
    uint32_t dt = hud_port_millis() - t0;
    if (dt > 255) dt = 255;
    if (dt > a.flush_ms_max) a.flush_ms_max = (uint8_t)dt;
    return ok;
}

static void update_display(uint32_t now)
{
    /* Man hinh loi (long day, nhieu): dinh ky go ket bus va khoi dong lai. */
    if (!hud_oled_ok()) {
        if ((uint32_t)(now - a.oled_retry_ms) < HUD_OLED_RETRY_MS) return;
        a.oled_retry_ms = now;
        hud_port_oled_bus_recover();
        if (!hud_oled_init()) return;
        a.dirty = true;
        a.oled_refresh_ms = now;
        a.oled_reconfig_ms = now;
    }

    /* Chon man hinh */
    hud_screen_t s;
    if (a.test_mode != HUD_TEST_OFF)      s = HUD_SCREEN_TEST;
    else if (!a.connected)                s = HUD_SCREEN_WAIT;
    else if (a.model.nav.active)          s = HUD_SCREEN_NAV;
    else                                  s = HUD_SCREEN_IDLE;
    if (s != a.screen) {
        a.screen = s;
        a.screen_ms = now;
        a.dirty = true;
    }

    /* Do sang va tat man hinh khi cho lau */
    uint32_t on_screen = now - a.screen_ms;
    bool    power = true;
    uint8_t contrast = a.contrast;
    if (s == HUD_SCREEN_WAIT || s == HUD_SCREEN_IDLE) {
        if (on_screen >= HUD_DIM_AFTER_MS) contrast = HUD_CONTRAST_DIM;
        if (s == HUD_SCREEN_WAIT && on_screen >= HUD_OFF_AFTER_MS) power = false;
    }
    hud_oled_set_contrast(contrast);
    hud_oled_set_power(power);
    if (!power) { a.dirty = false; a.have_next = false; return; }

    if (HUD_OLED_RECONFIG_MS && (uint32_t)(now - a.oled_reconfig_ms) >= HUD_OLED_RECONFIG_MS) {
        a.oled_reconfig_ms = now;
        hud_oled_reconfig();
    }

    bool force_all = false;
    if ((uint32_t)(now - a.oled_refresh_ms) >= HUD_OLED_REFRESH_MS) {
        a.oled_refresh_ms = now;
        force_all = true;
        a.dirty = true;
    }
    if (a.have_next && (int32_t)(now - a.next_redraw_ms) >= 0) a.dirty = true;
    if (!a.dirty) return;

    hud_view_t v;
    v.screen       = s;
    v.nav          = &a.model.nav;
    v.icon         = (a.model.nav.active && a.model.nav.has_icon)
                     ? hud_model_find_icon(&a.model, a.model.nav.icon_hash) : NULL;
    v.now_ms       = now;
    v.screen_ms    = (s == HUD_SCREEN_TEST) ? a.test_ms : a.screen_ms;
    v.road_ms      = a.road_ms;
    v.test_mode    = a.test_mode;
    v.test_frame   = a.test_frame;
    v.test_fps_x10 = a.test_fps_x10;

    uint16_t next = hud_ui_render(&v);
    a.dirty = false;
    a.have_next = next != 0;
    a.next_redraw_ms = now + next;
    a.frames++;
    flush(force_all);
}

/* Che do do toc do: ve va day toan bo man hinh lien tuc, dem thoi gian. */
static bool run_anim_test(uint32_t now)
{
    if (a.test_mode != HUD_TEST_ANIM || a.test_fps_x10 != 0) return false;
    if (!hud_oled_ok()) return false;

    hud_view_t v;
    memset(&v, 0, sizeof(v));
    v.screen = HUD_SCREEN_TEST;
    v.nav = &a.model.nav;
    v.now_ms = now;
    v.screen_ms = a.test_ms;
    v.test_mode = HUD_TEST_ANIM;
    v.test_frame = a.test_frame;
    hud_ui_render(&v);
    a.frames++;
    if (!flush(true)) return false;
    a.test_frame++;

    if (a.test_frame >= HUD_TEST_ANIM_FRAMES) {
        uint32_t el = hud_port_millis() - a.test_ms;
        if (el == 0) el = 1;
        if (el > 0xFFFF) el = 0xFFFF;
        uint32_t fps10 = (uint32_t)HUD_TEST_ANIM_FRAMES * 10000u / el;
        if (fps10 == 0) fps10 = 1;
        if (fps10 > 0xFFFF) fps10 = 0xFFFF;
        a.test_fps_x10 = (uint16_t)fps10;
        a.test_result[0] = HUD_TEST_ANIM;
        put16(a.test_result + 1, HUD_TEST_ANIM_FRAMES);
        put16(a.test_result + 3, (uint16_t)el);
        a.pend_test_result = true;
        a.dirty = true;
        return false;
    }
    return true;
}

/* ------------------------------------------------------------ */

void hud_app_init(void)
{
    memset(&a, 0, sizeof(a));
    hud_model_init(&a.model);
    hud_rx_init(&a.rx);
    hud_tx_init(&a.tx);
    a.contrast = HUD_CONTRAST_DEFAULT;
    a.boot_ms = hud_port_millis();
    a.screen = HUD_SCREEN_WAIT;
    a.screen_ms = a.boot_ms;
    a.oled_refresh_ms = a.boot_ms;
    a.oled_reconfig_ms = a.boot_ms;
    a.oled_retry_ms = a.boot_ms;
    a.dirty = true;
    hud_ui_init();
    hud_port_oled_bus_recover();
    hud_oled_init();
}

bool hud_app_tick(void)
{
    uint32_t now = hud_port_millis();
    bool busy = false;

    hud_rx_tick(&a.rx, now);
    if (a.icon_req_recent && (uint32_t)(now - a.icon_req_ms) >= HUD_ICON_REQ_RETRY_MS) {
        a.icon_req_recent = false;
        want_icon(now);                            /* dien thoai chua gui anh: hoi lai */
    }
    if (a.test_mode != HUD_TEST_OFF && (uint32_t)(now - a.test_ms) >= HUD_TEST_TIMEOUT_MS)
        set_test_mode(HUD_TEST_OFF, now);

    pump_tx(now);

    if (run_anim_test(now)) busy = true;
    else                    update_display(now);

    pump_tx(hud_port_millis());
    return busy;
}

void hud_app_get_stats(hud_app_stats_t *s)
{
    s->connected    = a.connected;
    s->screen       = (uint8_t)a.screen;
    s->test_mode    = a.test_mode;
    s->oled_ok      = hud_oled_ok();
    s->rx_ok        = a.rx.n_ok;
    s->rx_errors    = hud_rx_errors(&a.rx);
    s->oled_errors  = hud_oled_errors();
    s->flush_ms_max = a.flush_ms_max;
    s->frames       = a.frames;
}
