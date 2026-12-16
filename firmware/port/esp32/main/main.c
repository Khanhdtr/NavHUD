/* NavHUD - phan rieng cho ESP32-WROOM-32 (ESP-IDF, NimBLE).
 *
 * Cung cap cho phan loi nhung gi hud_port.h yeu cau: dong ho, Bluetooth LE (dich vu Nordic UART,
 * cung ma dich vu 128 bit nhu ban nRF51 nen app Android khong phai doi), I2C toi OLED, watchdog.
 *
 * Moi xu ly cua phan loi chay trong mot tac vu duy nhat (tac vu chinh). Ngan xep Bluetooth chay o
 * tac vu rieng, chi bo su kien (ket noi, ngat, goi nhan duoc) vao hang doi de tac vu chinh lay ra.
 */
#include <stdint.h>
#include <stdbool.h>
#include <string.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"
#include "esp_err.h"
#include "esp_log.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "esp_task_wdt.h"
#include "esp_rom_sys.h"
#include "nvs_flash.h"
#include "driver/gpio.h"
#include "driver/i2c.h"

#include "nimble/nimble_port.h"
#include "nimble/nimble_port_freertos.h"
#include "host/ble_hs.h"
#include "host/util/util.h"
#include "services/gap/ble_svc_gap.h"
#include "services/gatt/ble_svc_gatt.h"

#include "board_config.h"
#include "hud_app.h"
#include "hud_port.h"
#include "hud_config.h"

static const char *TAG = "navhud";

#define I2C_PORT        I2C_NUM_0
#define I2C_TIMEOUT_MS  20
#define WDT_TIMEOUT_MS  4000
#define EVT_QUEUE_LEN   64
#define EVT_PER_LOOP    16          /* toi da so su kien xu ly moi vong, de vong ve man hinh khong bi do */

/* ------------------------------------------------------------ hang doi su kien Bluetooth -> tac vu chinh */

typedef enum { EVT_CONNECT, EVT_DISCONNECT, EVT_RX } evt_type_t;

typedef struct {
    uint8_t type;
    uint8_t len;
    uint8_t data[HUD_PKT_MAX];
} evt_t;

static QueueHandle_t   m_queue;
static volatile uint16_t m_conn = BLE_HS_CONN_HANDLE_NONE;
static volatile bool   m_notify_on;
static uint16_t        m_tx_handle;
static uint8_t         m_own_addr_type;

static void post(uint8_t type, const uint8_t *data, uint8_t len)
{
    evt_t e = { .type = type, .len = len };
    if (len) memcpy(e.data, data, len);
    /* Hang doi day thi bo goi: giao thuc co so thu tu va CRC nen ban tin hong se duoc gui lai */
    xQueueSend(m_queue, &e, 0);
}

/* ------------------------------------------------------------ ly do khoi dong lai */

static uint8_t m_reset_reason;
static uint8_t m_fault_code;

static void read_reset_info(void)
{
    m_fault_code = HUD_FAULT_NONE;
    switch (esp_reset_reason()) {
    case ESP_RST_POWERON:   m_reset_reason = HUD_RESET_POWER_ON; break;
    case ESP_RST_EXT:       m_reset_reason = HUD_RESET_PIN; break;
    case ESP_RST_SW:        m_reset_reason = HUD_RESET_SOFT; break;
    case ESP_RST_PANIC:     m_reset_reason = HUD_RESET_LOCKUP; m_fault_code = HUD_FAULT_HARDFAULT; break;
    case ESP_RST_INT_WDT:
    case ESP_RST_TASK_WDT:
    case ESP_RST_WDT:       m_reset_reason = HUD_RESET_WATCHDOG; break;
    default:                m_reset_reason = HUD_RESET_OTHER; break;   /* mat dien (brownout), ngu sau... */
    }
}

uint8_t hud_port_reset_reason(void) { return m_reset_reason; }
uint8_t hud_port_fault_code(void)   { return m_fault_code; }

uint16_t hud_port_stack_free(void)
{
    uint32_t bytes = (uint32_t)uxTaskGetStackHighWaterMark(NULL) * sizeof(StackType_t);
    return bytes > 0xFFFEu ? 0xFFFEu : (uint16_t)bytes;
}

uint32_t hud_port_millis(void) { return (uint32_t)(esp_timer_get_time() / 1000); }

/* ------------------------------------------------------------ den bao */

static void led_set(bool on)
{
#if HUD_PIN_LED != 0xFF
    gpio_set_level(HUD_PIN_LED, (on != (HUD_LED_ACTIVE_LOW != 0)) ? 1 : 0);
#else
    (void)on;
#endif
}

/* ------------------------------------------------------------ I2C toi OLED */

static bool m_i2c_up;

void hud_port_oled_bus_recover(void)
{
    if (m_i2c_up) {
        i2c_driver_delete(I2C_PORT);
        m_i2c_up = false;
    }

    /* Tu dieu khien hai chan (cuc mang ho + keo len): neu man hinh dang giu SDA thi cap
     * 9 xung clock cho no nha ra, roi tao dieu kien STOP. */
    const gpio_num_t scl = HUD_PIN_SCL, sda = HUD_PIN_SDA;
    gpio_set_direction(scl, GPIO_MODE_INPUT_OUTPUT_OD);
    gpio_set_direction(sda, GPIO_MODE_INPUT_OUTPUT_OD);
    gpio_set_pull_mode(scl, GPIO_PULLUP_ONLY);
    gpio_set_pull_mode(sda, GPIO_PULLUP_ONLY);
    gpio_set_level(scl, 1);
    gpio_set_level(sda, 1);
    esp_rom_delay_us(5);
    for (int i = 0; i < 9; i++) {
        gpio_set_level(scl, 0); esp_rom_delay_us(5);
        gpio_set_level(scl, 1); esp_rom_delay_us(5);
    }
    gpio_set_level(sda, 0); esp_rom_delay_us(5);
    gpio_set_level(sda, 1); esp_rom_delay_us(5);

    i2c_config_t cfg = {
        .mode = I2C_MODE_MASTER,
        .sda_io_num = HUD_PIN_SDA,
        .scl_io_num = HUD_PIN_SCL,
        .sda_pullup_en = GPIO_PULLUP_ENABLE,
        .scl_pullup_en = GPIO_PULLUP_ENABLE,
        .master.clk_speed = 400000,
    };
    if (i2c_param_config(I2C_PORT, &cfg) == ESP_OK &&
        i2c_driver_install(I2C_PORT, I2C_MODE_MASTER, 0, 0, 0) == ESP_OK)
        m_i2c_up = true;
}

bool hud_port_oled_write(uint8_t ctrl, const uint8_t *data, uint16_t len)
{
    static uint8_t buf[1 + 128];
    if (!m_i2c_up || len > 128) return false;
    buf[0] = ctrl;
    memcpy(buf + 1, data, len);
    return i2c_master_write_to_device(I2C_PORT, HUD_OLED_I2C_ADDR, buf, (size_t)len + 1,
                                      pdMS_TO_TICKS(I2C_TIMEOUT_MS)) == ESP_OK;
}

/* ------------------------------------------------------------ Bluetooth LE: dich vu Nordic UART */

/* 6E400001-B5A3-F393-E0A9-E50E24DCCA9E (dich vu), ...0002 (app ghi vao day), ...0003 (HUD gui len) */
static const ble_uuid128_t UUID_NUS = BLE_UUID128_INIT(
    0x9E, 0xCA, 0xDC, 0x24, 0x0E, 0xE5, 0xA9, 0xE0, 0x93, 0xF3, 0xA3, 0xB5, 0x01, 0x00, 0x40, 0x6E);
static const ble_uuid128_t UUID_NUS_RX = BLE_UUID128_INIT(
    0x9E, 0xCA, 0xDC, 0x24, 0x0E, 0xE5, 0xA9, 0xE0, 0x93, 0xF3, 0xA3, 0xB5, 0x02, 0x00, 0x40, 0x6E);
static const ble_uuid128_t UUID_NUS_TX = BLE_UUID128_INIT(
    0x9E, 0xCA, 0xDC, 0x24, 0x0E, 0xE5, 0xA9, 0xE0, 0x93, 0xF3, 0xA3, 0xB5, 0x03, 0x00, 0x40, 0x6E);

bool hud_port_ble_send(const uint8_t *pkt, uint8_t len)
{
    uint16_t conn = m_conn;
    if (conn == BLE_HS_CONN_HANDLE_NONE || !m_notify_on) return false;
    struct os_mbuf *om = ble_hs_mbuf_from_flat(pkt, len);
    if (!om) return false;
    return ble_gatts_notify_custom(conn, m_tx_handle, om) == 0;     /* ham nay tu giai phong om */
}

static int nus_rx_access(uint16_t conn, uint16_t attr, struct ble_gatt_access_ctxt *ctxt, void *arg)
{
    (void)conn; (void)attr; (void)arg;
    if (ctxt->op != BLE_GATT_ACCESS_OP_WRITE_CHR) return BLE_ATT_ERR_UNLIKELY;
    uint8_t buf[HUD_PKT_MAX];
    uint16_t n = 0;
    if (OS_MBUF_PKTLEN(ctxt->om) <= sizeof(buf) &&
        ble_hs_mbuf_to_flat(ctxt->om, buf, sizeof(buf), &n) == 0 && n > 0)
        post(EVT_RX, buf, (uint8_t)n);
    return 0;
}

static int nus_tx_access(uint16_t conn, uint16_t attr, struct ble_gatt_access_ctxt *ctxt, void *arg)
{
    (void)conn; (void)attr; (void)ctxt; (void)arg;
    return BLE_ATT_ERR_READ_NOT_PERMITTED;       /* chi gui bang thong bao */
}

static const struct ble_gatt_svc_def GATT_SVCS[] = {
    {
        .type = BLE_GATT_SVC_TYPE_PRIMARY,
        .uuid = &UUID_NUS.u,
        .characteristics = (struct ble_gatt_chr_def[]) {
            { .uuid = &UUID_NUS_RX.u, .access_cb = nus_rx_access,
              .flags = BLE_GATT_CHR_F_WRITE | BLE_GATT_CHR_F_WRITE_NO_RSP },
            { .uuid = &UUID_NUS_TX.u, .access_cb = nus_tx_access, .val_handle = &m_tx_handle,
              .flags = BLE_GATT_CHR_F_NOTIFY },
            { 0 },
        },
    },
    { 0 },
};

static int gap_event(struct ble_gap_event *ev, void *arg);

static void advertise(void)
{
    /* Mot goi quang ba (29/31 byte): co + ma dich vu 128 bit + ten, de dien thoai loc theo ma dich vu */
    struct ble_hs_adv_fields f;
    memset(&f, 0, sizeof(f));
    f.flags = BLE_HS_ADV_F_DISC_GEN | BLE_HS_ADV_F_BREDR_UNSUP;
    f.uuids128 = (ble_uuid128_t *)&UUID_NUS;
    f.num_uuids128 = 1;
    f.uuids128_is_complete = 1;
    f.name = (const uint8_t *)HUD_DEVICE_NAME;
    f.name_len = (uint8_t)strlen(HUD_DEVICE_NAME);
    f.name_is_complete = 1;
    int rc = ble_gap_adv_set_fields(&f);
    if (rc != 0) { ESP_LOGE(TAG, "adv_set_fields %d", rc); return; }

    struct ble_gap_adv_params p;
    memset(&p, 0, sizeof(p));
    p.conn_mode = BLE_GAP_CONN_MODE_UND;          /* phat mai cho den khi co ket noi */
    p.disc_mode = BLE_GAP_DISC_MODE_GEN;
    p.itvl_min  = BLE_GAP_ADV_ITVL_MS(100);
    p.itvl_max  = BLE_GAP_ADV_ITVL_MS(100);
    rc = ble_gap_adv_start(m_own_addr_type, NULL, BLE_HS_FOREVER, &p, gap_event, NULL);
    if (rc != 0 && rc != BLE_HS_EALREADY) ESP_LOGE(TAG, "adv_start %d", rc);
}

static int gap_event(struct ble_gap_event *ev, void *arg)
{
    (void)arg;
    switch (ev->type) {
    case BLE_GAP_EVENT_CONNECT:
        ESP_LOGI(TAG, "BLE: ket noi, trang thai %d, handle %d", ev->connect.status, ev->connect.conn_handle);
        if (ev->connect.status == 0) {
            m_conn = ev->connect.conn_handle;
            m_notify_on = false;
            led_set(true);
            post(EVT_CONNECT, NULL, 0);
            /* Xin chu ky ket noi 15-30 ms nhu ban nRF51: anh mui ten (16 goi) den nhanh hon */
            struct ble_gap_upd_params up = {
                .itvl_min = 12, .itvl_max = 24, .latency = 0, .supervision_timeout = 400,
            };
            ble_gap_update_params(ev->connect.conn_handle, &up);
        } else {
            advertise();
        }
        break;

    case BLE_GAP_EVENT_DISCONNECT:
        ESP_LOGI(TAG, "BLE: ngat, ly do 0x%x", ev->disconnect.reason);
        m_conn = BLE_HS_CONN_HANDLE_NONE;
        m_notify_on = false;
        led_set(false);
        post(EVT_DISCONNECT, NULL, 0);
        advertise();
        break;

    case BLE_GAP_EVENT_SUBSCRIBE:
        if (ev->subscribe.attr_handle == m_tx_handle) {
            m_notify_on = ev->subscribe.cur_notify != 0;
            ESP_LOGI(TAG, "BLE: app %s nhan thong bao", m_notify_on ? "bat" : "tat");
        }
        break;

    case BLE_GAP_EVENT_MTU:
        ESP_LOGI(TAG, "BLE: MTU %d", ev->mtu.value);
        break;

    case BLE_GAP_EVENT_CONN_UPDATE:
        ESP_LOGI(TAG, "BLE: cap nhat tham so ket noi, trang thai %d", ev->conn_update.status);
        break;

    case BLE_GAP_EVENT_ADV_COMPLETE:
        advertise();
        break;

    case BLE_GAP_EVENT_REPEAT_PAIRING:
    default:
        break;
    }
    return 0;
}

static void on_sync(void)
{
    if (ble_hs_util_ensure_addr(0) != 0 || ble_hs_id_infer_auto(0, &m_own_addr_type) != 0) {
        ESP_LOGE(TAG, "khong lay duoc dia chi Bluetooth");
        return;
    }
    advertise();
}

static void on_reset(int reason) { ESP_LOGW(TAG, "ngan xep Bluetooth reset, ly do %d", reason); }

static void host_task(void *param)
{
    (void)param;
    nimble_port_run();                     /* chay cho den khi nimble_port_stop() */
    nimble_port_freertos_deinit();
}

static void ble_init(void)
{
    esp_err_t err = nvs_flash_init();
    if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        err = nvs_flash_init();
    }
    ESP_ERROR_CHECK(err);
    ESP_ERROR_CHECK(nimble_port_init());

    ble_hs_cfg.reset_cb = on_reset;
    ble_hs_cfg.sync_cb  = on_sync;

    ble_svc_gap_init();
    ble_svc_gatt_init();
    ESP_ERROR_CHECK(ble_gatts_count_cfg(GATT_SVCS));
    ESP_ERROR_CHECK(ble_gatts_add_svcs(GATT_SVCS));
    ESP_ERROR_CHECK(ble_svc_gap_device_name_set(HUD_DEVICE_NAME));
    nimble_port_freertos_init(host_task);
}

/* ------------------------------------------------------------ chan doan */

/* Hoi thu mot dia chi I2C: true neu co thiet bi tra loi ACK. */
static bool i2c_probe(uint8_t addr)
{
    i2c_cmd_handle_t cmd = i2c_cmd_link_create();
    i2c_master_start(cmd);
    i2c_master_write_byte(cmd, (uint8_t)((addr << 1) | I2C_MASTER_WRITE), true);
    i2c_master_stop(cmd);
    esp_err_t r = i2c_master_cmd_begin(I2C_PORT, cmd, pdMS_TO_TICKS(I2C_TIMEOUT_MS));
    i2c_cmd_link_delete(cmd);
    return r == ESP_OK;
}

static void log_oled_probe(void)
{
    bool a = i2c_probe(0x3C), b = i2c_probe(0x3D);
    if (a || b)
        ESP_LOGI(TAG, "I2C: thay man hinh o dia chi %s (cau hinh: 0x%02X), SDA=GPIO%d SCL=GPIO%d",
                 a ? "0x3C" : "0x3D", HUD_OLED_I2C_ADDR, HUD_PIN_SDA, HUD_PIN_SCL);
    else
        ESP_LOGW(TAG, "I2C: khong thay man hinh o 0x3C va 0x3D. Kiem tra day SDA=GPIO%d SCL=GPIO%d, nguon 3V3, GND",
                 HUD_PIN_SDA, HUD_PIN_SCL);
}

static void log_status(void)
{
    hud_app_stats_t s;
    hud_app_get_stats(&s);
    ESP_LOGI(TAG, "trang thai: ket noi=%d man hinh=%s nhan=%u loi_nhan=%u loi_man_hinh=%u khung=%u",
             (int)s.connected, s.oled_ok ? "tot" : "LOI", s.rx_ok, s.rx_errors, s.oled_errors, (unsigned)s.frames);
}

/* ------------------------------------------------------------ vong lap chinh */

static void dispatch(const evt_t *e)
{
    switch (e->type) {
    case EVT_CONNECT:    hud_app_on_connect(); break;
    case EVT_DISCONNECT: hud_app_on_disconnect(); break;
    case EVT_RX:         hud_app_on_rx(e->data, e->len); break;
    default: break;
    }
}

void app_main(void)
{
    read_reset_info();

#if HUD_PIN_LED != 0xFF
    gpio_reset_pin(HUD_PIN_LED);
    gpio_set_direction(HUD_PIN_LED, GPIO_MODE_OUTPUT);
#endif
    led_set(false);

    m_queue = xQueueCreate(EVT_QUEUE_LEN, sizeof(evt_t));
    ble_init();

    /* Watchdog: tac vu chinh phai bao "con song" it nhat moi 4 s, khong thi chip tu khoi dong lai */
    esp_task_wdt_config_t wdt = { .timeout_ms = WDT_TIMEOUT_MS, .idle_core_mask = 0, .trigger_panic = true };
    esp_err_t werr = esp_task_wdt_init(&wdt);
    if (werr == ESP_ERR_INVALID_STATE) werr = esp_task_wdt_reconfigure(&wdt);   /* da co san thi chi doi cau hinh */
    ESP_ERROR_CHECK(werr);
    ESP_ERROR_CHECK(esp_task_wdt_add(NULL));

    hud_app_init();                                    /* khoi dong I2C + man hinh ben trong */
    ESP_LOGI(TAG, "NavHUD %d.%d san sang, ten Bluetooth \"%s\"", HUD_FW_MAJOR, HUD_FW_MINOR, HUD_DEVICE_NAME);
    log_oled_probe();

    bool busy = false;
    uint32_t next_log = hud_port_millis() + 10000u;
    for (;;) {
        evt_t e;
        TickType_t wait = busy ? 0 : pdMS_TO_TICKS(HUD_ANIM_STEP_MS);
        for (int n = 0; n < EVT_PER_LOOP && xQueueReceive(m_queue, &e, wait) == pdTRUE; n++) {
            dispatch(&e);
            wait = 0;
        }
        busy = hud_app_tick();
        esp_task_wdt_reset();
        if ((int32_t)(hud_port_millis() - next_log) >= 0) {       /* moi 10 s mot dong tom tat */
            next_log += 10000u;
            log_status();
        }
    }
}
