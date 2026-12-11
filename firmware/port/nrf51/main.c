/* NavHUD - phan gan voi chip nRF51822 (nRF5 SDK 12.3 + SoftDevice S130 v2.0.1).
 *
 * Nguyen tac de chay ben:
 *  - Moi xu ly (su kien BLE, ve man hinh) deu chay trong vong lap chinh, khong chay trong ngat.
 *  - Khong cap phat dong, khong ghi flash khi chay, khong ghep doi/luu khoa.
 *  - I2C tu viet co gioi han thoi gian cho tung byte, loi thi go ket bus roi khoi dong lai man hinh.
 *  - Watchdog 4 giay. Moi loi nghiem trong deu ghi ma loi roi reset, khong bao gio dung treo.
 */
#include <stdint.h>
#include <stdbool.h>
#include <string.h>
#include "nordic_common.h"
#include "nrf.h"
#include "nrf_gpio.h"
#include "nrf_delay.h"
#include "nrf_sdm.h"
#include "ble.h"
#include "ble_hci.h"
#include "ble_gap.h"
#include "ble_advdata.h"
#include "ble_conn_params.h"
#include "ble_nus.h"
#include "softdevice_handler.h"
#include "app_timer.h"
#include "app_error.h"
#include "nrf_drv_wdt.h"

#include "board_config.h"
#include "hud_app.h"
#include "hud_port.h"
#include "hud_config.h"

#define CENTRAL_LINK_COUNT       0
#define PERIPHERAL_LINK_COUNT    1

#define APP_TIMER_PRESCALER      0                     /* 32768 Hz */
#define APP_TIMER_OP_QUEUE_SIZE  4
#define TICK_INTERVAL            APP_TIMER_TICKS(HUD_ANIM_STEP_MS, APP_TIMER_PRESCALER)

#define ADV_INTERVAL             MSEC_TO_UNITS(100, UNIT_0_625_MS)
#define MIN_CONN_INTERVAL        MSEC_TO_UNITS(15, UNIT_1_25_MS)
#define MAX_CONN_INTERVAL        MSEC_TO_UNITS(30, UNIT_1_25_MS)
#define SLAVE_LATENCY            0
#define CONN_SUP_TIMEOUT         MSEC_TO_UNITS(4000, UNIT_10_MS)
#define FIRST_CONN_PARAMS_UPDATE_DELAY  APP_TIMER_TICKS(5000, APP_TIMER_PRESCALER)
#define NEXT_CONN_PARAMS_UPDATE_DELAY   APP_TIMER_TICKS(30000, APP_TIMER_PRESCALER)
#define MAX_CONN_PARAMS_UPDATE_COUNT    3

#define NUS_SERVICE_UUID_TYPE    BLE_UUID_TYPE_VENDOR_BEGIN

#if HUD_LFCLK_XTAL
#define LFCLK_CFG { .source = NRF_CLOCK_LF_SRC_XTAL, .rc_ctiv = 0, .rc_temp_ctiv = 0, \
                    .xtal_accuracy = NRF_CLOCK_LF_XTAL_ACCURACY_20_PPM }
#else
#define LFCLK_CFG { .source = NRF_CLOCK_LF_SRC_RC, .rc_ctiv = 16, .rc_temp_ctiv = 2, \
                    .xtal_accuracy = NRF_CLOCK_LF_XTAL_ACCURACY_250_PPM }
#endif

static ble_nus_t          m_nus;
static uint16_t           m_conn_handle = BLE_CONN_HANDLE_INVALID;
static volatile bool      m_sd_evt_pending;
static volatile bool      m_tick_pending;
static nrf_drv_wdt_channel_id m_wdt_channel;
APP_TIMER_DEF(m_tick_timer);

/* ------------------------------------------------------------ ghi nhan loi qua lan reset */

/* Vung RAM khong bi xoa khi reset mem: giu ma loi de bao len dien thoai sau khi khoi dong lai. */
#define FAULT_MAGIC 0xFA17C0DEu
static volatile struct { uint32_t magic; uint32_t code; } m_fault_rec __attribute__((section(".noinit")));
static uint8_t m_reset_reason;
static uint8_t m_fault_code;

static void fault_reset(uint8_t code)
{
    m_fault_rec.magic = FAULT_MAGIC;
    m_fault_rec.code  = code;
    NVIC_SystemReset();
    for (;;) { }
}

/* Thu vien Nordic va SoftDevice goi ham nay khi gap loi khong xu ly duoc. */
void app_error_fault_handler(uint32_t id, uint32_t pc, uint32_t info)
{
    (void)pc; (void)info;
    fault_reset(id == NRF_FAULT_ID_SDK_ERROR ? HUD_FAULT_APP_ERROR : HUD_FAULT_SD_ASSERT);
}

void HardFault_Handler(void)
{
    fault_reset(HUD_FAULT_HARDFAULT);
}

static void read_reset_info(void)
{
    uint32_t r = NRF_POWER->RESETREAS;
    NRF_POWER->RESETREAS = r;                          /* ghi 1 de xoa */
    m_reset_reason = HUD_RESET_POWER_ON;
    if (r & POWER_RESETREAS_RESETPIN_Msk) m_reset_reason |= HUD_RESET_PIN;
    if (r & POWER_RESETREAS_DOG_Msk)      m_reset_reason |= HUD_RESET_WATCHDOG;
    if (r & POWER_RESETREAS_SREQ_Msk)     m_reset_reason |= HUD_RESET_SOFT;
    if (r & POWER_RESETREAS_LOCKUP_Msk)   m_reset_reason |= HUD_RESET_LOCKUP;
    if (r & ~(POWER_RESETREAS_RESETPIN_Msk | POWER_RESETREAS_DOG_Msk |
              POWER_RESETREAS_SREQ_Msk | POWER_RESETREAS_LOCKUP_Msk))
        m_reset_reason |= HUD_RESET_OTHER;

    m_fault_code = HUD_FAULT_NONE;
    if (m_fault_rec.magic == FAULT_MAGIC && (r & POWER_RESETREAS_SREQ_Msk))
        m_fault_code = (uint8_t)m_fault_rec.code;
    m_fault_rec.magic = 0;
}

uint8_t hud_port_reset_reason(void) { return m_reset_reason; }
uint8_t hud_port_fault_code(void)   { return m_fault_code; }

/* ------------------------------------------------------------ do muc dung ngan xep */

extern uint32_t __StackLimit, __StackTop;
#define STACK_FILL 0xA5A5A5A5u

static void stack_paint(void)
{
    uint32_t *sp = (uint32_t *)__get_MSP();
    for (uint32_t *p = &__StackLimit; p < sp - 8; p++) *p = STACK_FILL;
}

uint16_t hud_port_stack_free(void)
{
    uint32_t *p = &__StackLimit;
    while (p < &__StackTop && *p == STACK_FILL) p++;
    return (uint16_t)((uint32_t)p - (uint32_t)&__StackLimit);
}

/* ------------------------------------------------------------ dong ho */

uint32_t hud_port_millis(void)
{
    static uint32_t last_cnt, frac, ms;
    uint32_t cnt  = app_timer_cnt_get();
    uint32_t diff = (cnt - last_cnt) & 0x00FFFFFFu;    /* bo dem RTC 24 bit */
    last_cnt = cnt;
    frac += diff * 1000u;
    ms   += frac >> 15;                                /* 32768 nhip moi giay */
    frac &= 0x7FFFu;
    return ms;
}

static void wdt_event_handler(void)
{
    /* chi con vai chuc micro giay truoc khi chip reset: khong lam gi */
}

static void tick_handler(void *ctx)
{
    (void)ctx;
    m_tick_pending = true;
}

/* ------------------------------------------------------------ I2C toi OLED */

#define TWI              NRF_TWI0
#define TWI_BYTE_WAIT_US 2000u                         /* 1 byte o 400 kHz mat 23 us; qua 2 ms la ket */

#define PIN_CNF_I2C(dir) ((GPIO_PIN_CNF_SENSE_Disabled << GPIO_PIN_CNF_SENSE_Pos)     \
                        | (GPIO_PIN_CNF_DRIVE_S0D1 << GPIO_PIN_CNF_DRIVE_Pos)       \
                        | (GPIO_PIN_CNF_PULL_Pullup << GPIO_PIN_CNF_PULL_Pos)       \
                        | (GPIO_PIN_CNF_INPUT_Connect << GPIO_PIN_CNF_INPUT_Pos)    \
                        | ((dir) << GPIO_PIN_CNF_DIR_Pos))

void hud_port_oled_bus_recover(void)
{
    TWI->ENABLE = TWI_ENABLE_ENABLE_Disabled << TWI_ENABLE_ENABLE_Pos;
    /* tat nguon khoi TWI roi bat lai de dua no ve trang thai sach */
    TWI->POWER = 0;
    nrf_delay_us(5);
    TWI->POWER = 1;

    /* Tu dieu khien hai chan (cuc mang ho + keo len): neu man hinh dang giu SDA thi cap
     * 9 xung clock cho no nha ra, roi tao dieu kien STOP. */
    NRF_GPIO->OUTSET = (1u << HUD_PIN_SCL) | (1u << HUD_PIN_SDA);
    NRF_GPIO->PIN_CNF[HUD_PIN_SCL] = PIN_CNF_I2C(GPIO_PIN_CNF_DIR_Output);
    NRF_GPIO->PIN_CNF[HUD_PIN_SDA] = PIN_CNF_I2C(GPIO_PIN_CNF_DIR_Output);
    nrf_delay_us(5);
    for (uint8_t i = 0; i < 9; i++) {
        NRF_GPIO->OUTCLR = 1u << HUD_PIN_SCL; nrf_delay_us(5);
        NRF_GPIO->OUTSET = 1u << HUD_PIN_SCL; nrf_delay_us(5);
    }
    NRF_GPIO->OUTCLR = 1u << HUD_PIN_SDA; nrf_delay_us(5);
    NRF_GPIO->OUTSET = 1u << HUD_PIN_SDA; nrf_delay_us(5);

    /* Giao hai chan cho khoi TWI: theo tai lieu chip, chan phai o che do vao, cuc mang ho */
    NRF_GPIO->PIN_CNF[HUD_PIN_SCL] = PIN_CNF_I2C(GPIO_PIN_CNF_DIR_Input);
    NRF_GPIO->PIN_CNF[HUD_PIN_SDA] = PIN_CNF_I2C(GPIO_PIN_CNF_DIR_Input);
    TWI->PSELSCL   = HUD_PIN_SCL;
    TWI->PSELSDA   = HUD_PIN_SDA;
    TWI->FREQUENCY = TWI_FREQUENCY_FREQUENCY_K400 << TWI_FREQUENCY_FREQUENCY_Pos;
    TWI->ADDRESS   = HUD_OLED_I2C_ADDR;
    TWI->SHORTS    = 0;
    TWI->INTENCLR  = 0xFFFFFFFFu;
    TWI->ENABLE    = TWI_ENABLE_ENABLE_Enabled << TWI_ENABLE_ENABLE_Pos;
}

static bool twi_wait(volatile uint32_t *event)
{
    for (uint32_t t = 0; t < TWI_BYTE_WAIT_US; t += 2) {
        if (*event) { *event = 0; return true; }
        if (TWI->EVENTS_ERROR) return false;
        nrf_delay_us(2);
    }
    return false;
}

static bool twi_send(uint8_t b)
{
    TWI->TXD = b;
    return twi_wait(&TWI->EVENTS_TXDSENT);
}

bool hud_port_oled_write(uint8_t ctrl, const uint8_t *data, uint16_t len)
{
    bool ok = true;

    TWI->EVENTS_ERROR   = 0;
    TWI->EVENTS_TXDSENT = 0;
    TWI->EVENTS_STOPPED = 0;
    TWI->ERRORSRC       = TWI->ERRORSRC;               /* ghi 1 de xoa */
    TWI->TASKS_STARTTX  = 1;

    if (!twi_send(ctrl)) ok = false;
    for (uint16_t i = 0; ok && i < len; i++)
        if (!twi_send(data[i])) ok = false;

    TWI->TASKS_STOP = 1;
    if (!twi_wait(&TWI->EVENTS_STOPPED)) ok = false;
    if (TWI->EVENTS_ERROR) { TWI->EVENTS_ERROR = 0; ok = false; }
    return ok;
}

/* ------------------------------------------------------------ BLE */

bool hud_port_ble_send(const uint8_t *pkt, uint8_t len)
{
    if (m_conn_handle == BLE_CONN_HANDLE_INVALID) return false;
    return ble_nus_string_send(&m_nus, (uint8_t *)pkt, len) == NRF_SUCCESS;
}

static void nus_data_handler(ble_nus_t *p_nus, uint8_t *p_data, uint16_t length)
{
    (void)p_nus;
    if (length <= HUD_PKT_MAX) hud_app_on_rx(p_data, (uint8_t)length);
}

static void advertising_start(void)
{
    ble_gap_adv_params_t p;
    memset(&p, 0, sizeof(p));
    p.type     = BLE_GAP_ADV_TYPE_ADV_IND;
    p.fp       = BLE_GAP_ADV_FP_ANY;
    p.interval = ADV_INTERVAL;
    p.timeout  = 0;                                    /* phat mai cho den khi co ket noi */
    uint32_t err = sd_ble_gap_adv_start(&p);
    if (err != NRF_ERROR_INVALID_STATE) APP_ERROR_CHECK(err);
}

static void led_set(bool on)
{
#if HUD_PIN_LED != 0xFF
    if (on == (HUD_LED_ACTIVE_LOW ? false : true)) NRF_GPIO->OUTSET = 1u << HUD_PIN_LED;
    else                                           NRF_GPIO->OUTCLR = 1u << HUD_PIN_LED;
#else
    (void)on;
#endif
}

static void on_ble_evt(ble_evt_t *p_ble_evt)
{
    uint32_t err;
    switch (p_ble_evt->header.evt_id) {
    case BLE_GAP_EVT_CONNECTED:
        m_conn_handle = p_ble_evt->evt.gap_evt.conn_handle;
        led_set(true);
        hud_app_on_connect();
        break;

    case BLE_GAP_EVT_DISCONNECTED:
        m_conn_handle = BLE_CONN_HANDLE_INVALID;
        m_nus.is_notification_enabled = false;
        led_set(false);
        hud_app_on_disconnect();
        advertising_start();
        break;

    case BLE_GAP_EVT_SEC_PARAMS_REQUEST:               /* khong ho tro ghep doi */
        err = sd_ble_gap_sec_params_reply(m_conn_handle, BLE_GAP_SEC_STATUS_PAIRING_NOT_SUPP, NULL, NULL);
        if (err != NRF_ERROR_INVALID_STATE) APP_ERROR_CHECK(err);
        break;

    case BLE_GATTS_EVT_SYS_ATTR_MISSING:
        err = sd_ble_gatts_sys_attr_set(m_conn_handle, NULL, 0, 0);
        if (err != NRF_ERROR_INVALID_STATE) APP_ERROR_CHECK(err);
        break;

    case BLE_EVT_USER_MEM_REQUEST:                     /* ghi dai nhieu doan: khong cap bo nho, tu choi */
        err = sd_ble_user_mem_reply(p_ble_evt->evt.common_evt.conn_handle, NULL);
        if (err != NRF_ERROR_INVALID_STATE) APP_ERROR_CHECK(err);
        break;

    case BLE_GATTC_EVT_TIMEOUT:
    case BLE_GATTS_EVT_TIMEOUT:                        /* giao thuc GATT bi treo: ngat de dien thoai noi lai */
        err = sd_ble_gap_disconnect(m_conn_handle, BLE_HCI_REMOTE_USER_TERMINATED_CONNECTION);
        if (err != NRF_ERROR_INVALID_STATE) APP_ERROR_CHECK(err);
        break;

    case BLE_GATTS_EVT_RW_AUTHORIZE_REQUEST: {
        ble_gatts_rw_authorize_reply_params_t auth;
        memset(&auth, 0, sizeof(auth));
        auth.type = p_ble_evt->evt.gatts_evt.params.authorize_request.type;
        if (auth.type != BLE_GATTS_AUTHORIZE_TYPE_INVALID) {
            auth.params.write.gatt_status = BLE_GATT_STATUS_ATTERR_APP_BEGIN;
            err = sd_ble_gatts_rw_authorize_reply(p_ble_evt->evt.gatts_evt.conn_handle, &auth);
            if (err != NRF_ERROR_INVALID_STATE) APP_ERROR_CHECK(err);
        }
        break;
    }

    default:
        break;
    }
}

static void ble_evt_dispatch(ble_evt_t *p_ble_evt)
{
    ble_conn_params_on_ble_evt(p_ble_evt);
    ble_nus_on_ble_evt(&m_nus, p_ble_evt);
    on_ble_evt(p_ble_evt);
}

/* SoftDevice bao co su kien: chi dat co, vong lap chinh se lay ra xu ly. */
static uint32_t sd_evt_schedule(void)
{
    m_sd_evt_pending = true;
    return NRF_SUCCESS;
}

static void conn_params_error_handler(uint32_t nrf_error)
{
    APP_ERROR_HANDLER(nrf_error);
}

static void ble_init(void)
{
    uint32_t err;
    nrf_clock_lf_cfg_t clock_lf_cfg = LFCLK_CFG;

    SOFTDEVICE_HANDLER_INIT(&clock_lf_cfg, sd_evt_schedule);

    ble_enable_params_t enable;
    err = softdevice_enable_get_default_config(CENTRAL_LINK_COUNT, PERIPHERAL_LINK_COUNT, &enable);
    APP_ERROR_CHECK(err);
    err = softdevice_enable(&enable);
    APP_ERROR_CHECK(err);
    err = softdevice_ble_evt_handler_set(ble_evt_dispatch);
    APP_ERROR_CHECK(err);

    /* Ten thiet bi va tham so ket noi mong muon */
    ble_gap_conn_sec_mode_t sec;
    BLE_GAP_CONN_SEC_MODE_SET_OPEN(&sec);
    err = sd_ble_gap_device_name_set(&sec, (const uint8_t *)HUD_DEVICE_NAME, strlen(HUD_DEVICE_NAME));
    APP_ERROR_CHECK(err);

    ble_gap_conn_params_t gap;
    memset(&gap, 0, sizeof(gap));
    gap.min_conn_interval = MIN_CONN_INTERVAL;
    gap.max_conn_interval = MAX_CONN_INTERVAL;
    gap.slave_latency     = SLAVE_LATENCY;
    gap.conn_sup_timeout  = CONN_SUP_TIMEOUT;
    err = sd_ble_gap_ppcp_set(&gap);
    APP_ERROR_CHECK(err);

    /* Dich vu truyen du lieu kieu cong noi tiep cua Nordic */
    ble_nus_init_t nus_init;
    memset(&nus_init, 0, sizeof(nus_init));
    nus_init.data_handler = nus_data_handler;
    err = ble_nus_init(&m_nus, &nus_init);
    APP_ERROR_CHECK(err);

    ble_conn_params_init_t cp;
    memset(&cp, 0, sizeof(cp));
    cp.p_conn_params                  = NULL;
    cp.first_conn_params_update_delay = FIRST_CONN_PARAMS_UPDATE_DELAY;
    cp.next_conn_params_update_delay  = NEXT_CONN_PARAMS_UPDATE_DELAY;
    cp.max_conn_params_update_count   = MAX_CONN_PARAMS_UPDATE_COUNT;
    cp.start_on_notify_cccd_handle    = BLE_GATT_HANDLE_INVALID;
    cp.disconnect_on_fail             = false;
    cp.evt_handler                    = NULL;
    cp.error_handler                  = conn_params_error_handler;
    err = ble_conn_params_init(&cp);
    APP_ERROR_CHECK(err);

    /* Goi quang ba (29/31 byte): co + ma dich vu 128 bit + ten. De chung mot goi cho dien thoai loc de. */
    ble_advdata_t adv;
    ble_uuid_t uuids[] = { { BLE_UUID_NUS_SERVICE, NUS_SERVICE_UUID_TYPE } };
    memset(&adv, 0, sizeof(adv));
    adv.name_type               = BLE_ADVDATA_FULL_NAME;
    adv.include_appearance      = false;
    adv.flags                   = BLE_GAP_ADV_FLAGS_LE_ONLY_GENERAL_DISC_MODE;
    adv.uuids_complete.uuid_cnt = 1;
    adv.uuids_complete.p_uuids  = uuids;
    err = ble_advdata_set(&adv, NULL);
    APP_ERROR_CHECK(err);
}

/* ------------------------------------------------------------ */

int main(void)
{
    uint32_t err;

    read_reset_info();
    stack_paint();

#if HUD_HFXO_32MHZ
    NRF_CLOCK->XTALFREQ = CLOCK_XTALFREQ_XTALFREQ_32MHz << CLOCK_XTALFREQ_XTALFREQ_Pos;
#endif
#if HUD_PIN_LED != 0xFF
    nrf_gpio_cfg_output(HUD_PIN_LED);
#endif
    led_set(false);

    APP_TIMER_INIT(APP_TIMER_PRESCALER, APP_TIMER_OP_QUEUE_SIZE, false);
    ble_init();

    err = app_timer_create(&m_tick_timer, APP_TIMER_MODE_REPEATED, tick_handler);
    APP_ERROR_CHECK(err);
    err = app_timer_start(m_tick_timer, TICK_INTERVAL, NULL);
    APP_ERROR_CHECK(err);

    nrf_drv_wdt_config_t wdt_cfg = NRF_DRV_WDT_DEAFULT_CONFIG;
    err = nrf_drv_wdt_init(&wdt_cfg, wdt_event_handler);
    APP_ERROR_CHECK(err);
    err = nrf_drv_wdt_channel_alloc(&m_wdt_channel);
    APP_ERROR_CHECK(err);
    nrf_drv_wdt_enable();

    hud_app_init();                                    /* khoi dong I2C + man hinh ben trong */
    advertising_start();

    for (;;) {
        if (m_sd_evt_pending) {
            m_sd_evt_pending = false;
            intern_softdevice_events_execute();        /* goi cac ham xu ly su kien BLE ngay tai day */
        }
        m_tick_pending = false;
        bool busy = hud_app_tick();
        nrf_drv_wdt_channel_feed(m_wdt_channel);

        if (!busy && !m_sd_evt_pending && !m_tick_pending) {
            err = sd_app_evt_wait();                   /* ngu cho den ngat ke tiep */
            APP_ERROR_CHECK(err);
        }
    }
}
