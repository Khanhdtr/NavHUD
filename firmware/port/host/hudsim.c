/* NavHUD - chay phan loi firmware tren may tinh de kiem thu khi chua co phan cung.
 *
 * Gia lap: dong ho, kenh BLE (in ra/doc vao theo dong), va man hinh OLED SSD1306/SH1106
 * (giai ma dung chuoi lenh ma firmware gui ra bus, tinh ca thoi gian truyen I2C 400 kHz).
 *
 * Lenh vao (stdin, moi lenh mot dong), ket thuc moi lenh in ra "ok":
 *   conn | disc            dien thoai ket noi / ngat
 *   rx <hex>               mot goi BLE tu dien thoai
 *   tick <ms>              cho thoi gian troi
 *   fb                     in trang thai man hinh: fb <on> <contrast> <hex 1024 byte, theo trang>
 *   stats                  in thong ke
 *   txbusy <n>             n lan gui BLE ke tiep bi tu choi (hang doi day)
 *   oledfail <n>           n lan ghi man hinh ke tiep bi loi bus
 *   oledreset              man hinh tu reset (sut nguon): tat, mat cau hinh, bo nho rac
 *   quit
 * Tham so dong lenh (tuy chon): thoi diem bat dau tinh bang ms, vi du 0xFFFFF000.
 * Dong ra khac: tx <hex>   mot goi firmware gui len dien thoai
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "hud_app.h"
#include "hud_port.h"
#include "hud_oled.h"
#include "hud_config.h"

/* ------------------------------------------------------------ dong ho ao */
static uint64_t m_now_us;
uint32_t hud_port_millis(void) { return (uint32_t)(m_now_us / 1000u); }

/* ------------------------------------------------------------ BLE ao */
static int m_tx_busy;
static bool m_connected;
static unsigned long m_tx_count;

bool hud_port_ble_send(const uint8_t *pkt, uint8_t len)
{
    if (!m_connected) return false;
    if (m_tx_busy > 0) { m_tx_busy--; return false; }
    printf("tx ");
    for (uint8_t i = 0; i < len; i++) printf("%02x", pkt[i]);
    printf("\n");
    m_tx_count++;
    return true;
}

/* ------------------------------------------------------------ OLED ao */
#define RAM_COLS 132
static struct {
    uint8_t ram[8][RAM_COLS];
    uint8_t page, col;
    bool    on, pump, inverse, all_on, seg_remap, com_rev;
    uint8_t contrast;
    uint8_t arg_cmd, arg_left;      /* lenh dang cho tham so */
    unsigned long unknown_cmds, bytes, writes, recovers;
} o;
static int m_oled_fail;

static void oled_power_on_reset(void)
{
    unsigned long u = o.unknown_cmds, b = o.bytes, w = o.writes, r = o.recovers;
    memset(&o, 0, sizeof(o));
    o.unknown_cmds = u; o.bytes = b; o.writes = w; o.recovers = r;
    o.contrast = 0x7F;
    for (int p = 0; p < 8; p++)
        for (int c = 0; c < RAM_COLS; c++) o.ram[p][c] = (uint8_t)(rand() & 0xFF);   /* bo nho rac */
}

static void oled_cmd_arg(uint8_t cmd, uint8_t v)
{
    switch (cmd) {
    case 0x81: o.contrast = v; break;
    case 0x8D: o.pump = (v & 0x04) != 0; break;      /* SSD1306 */
    case 0xAD: o.pump = (v & 0x01) != 0; break;      /* SH1106 */
    default: break;                                  /* D5 A8 D3 20 DA D9 DB: khong anh huong mo phong */
    }
}

static void oled_cmd(uint8_t c)
{
    if (o.arg_left) {
        oled_cmd_arg(o.arg_cmd, c);
        o.arg_left--;
        return;
    }
    if (c <= 0x0F)                 { o.col = (uint8_t)((o.col & 0xF0) | c); return; }
    if (c >= 0x10 && c <= 0x1F)    { o.col = (uint8_t)((o.col & 0x0F) | ((c & 0x0F) << 4)); return; }
    if (c >= 0x40 && c <= 0x7F)    return;           /* dong bat dau */
    if (c >= 0xB0 && c <= 0xB7)    { o.page = (uint8_t)(c & 7); return; }
    switch (c) {
    case 0x81: case 0xD5: case 0xA8: case 0xD3: case 0x8D: case 0xAD:
    case 0x20: case 0xDA: case 0xD9: case 0xDB:
        o.arg_cmd = c; o.arg_left = 1; return;
    case 0x21: case 0x22:
        o.arg_cmd = c; o.arg_left = 2; return;
    case 0xA0: o.seg_remap = false; return;
    case 0xA1: o.seg_remap = true;  return;
    case 0xC0: o.com_rev = false;   return;
    case 0xC8: o.com_rev = true;    return;
    case 0xA4: o.all_on = false;    return;
    case 0xA5: o.all_on = true;     return;
    case 0xA6: o.inverse = false;   return;
    case 0xA7: o.inverse = true;    return;
    case 0xAE: o.on = false;        return;
    case 0xAF: o.on = true;         return;
    case 0x2E: case 0xE3:           return;
    default:   o.unknown_cmds++;    return;
    }
}

bool hud_port_oled_write(uint8_t ctrl, const uint8_t *data, uint16_t len)
{
    /* thoi gian tren bus: START + (dia chi + byte dieu khien + du lieu) x 9 bit + STOP, 400 kHz */
    m_now_us += (uint64_t)(2 + len) * 9u * 1000000u / 400000u + 10u;
    o.writes++;
    if (m_oled_fail > 0) { m_oled_fail--; return false; }
    o.bytes += len;
    if (ctrl == 0x00) {
        o.arg_left = 0;                                /* moi lan truyen la mot chuoi lenh moi */
        for (uint16_t i = 0; i < len; i++) oled_cmd(data[i]);
    } else {
        for (uint16_t i = 0; i < len; i++) {
            if (o.col < RAM_COLS) o.ram[o.page][o.col] = data[i];
            o.col++;                                   /* che do theo trang: khong tu sang trang */
            if (o.col >= RAM_COLS) o.col = 0;
        }
    }
    return true;
}

void hud_port_oled_bus_recover(void) { o.recovers++; m_now_us += 200; }

uint8_t hud_port_reset_reason(void) { return HUD_RESET_POWER_ON; }
uint8_t hud_port_fault_code(void)   { return HUD_FAULT_NONE; }
uint16_t hud_port_stack_free(void)  { return 0xFFFF; }

/* Hinh nguoi dung nhin thay: 128 cot hien thi, theo dung huong lap. */
static void print_fb(void)
{
    int off = HUD_OLED_SH1106 ? 2 : 0;
    bool lit = o.on && o.pump;
    bool rot = !(o.seg_remap && o.com_rev);            /* A1 + C8 la huong chuan cua module */
    printf("fb %d %u ", lit ? 1 : 0, (unsigned)o.contrast);
    for (int p = 0; p < 8; p++) {
        for (int c = 0; c < 128; c++) {
            uint8_t v;
            if (!rot) v = o.ram[p][c + off];
            else {
                uint8_t s = o.ram[7 - p][127 - c + off], r = 0;
                for (int b = 0; b < 8; b++) if (s & (1 << b)) r |= (uint8_t)(0x80 >> b);
                v = r;
            }
            if (o.all_on) v = 0xFF;
            if (o.inverse) v = (uint8_t)~v;
            if (!lit) v = 0;
            printf("%02x", v);
        }
    }
    printf("\n");
}

/* ------------------------------------------------------------ vong lap */

static void run_tick(void)
{
    int guard = 0;
    while (hud_app_tick() && guard++ < 100000) { }
}

static int hexval(int c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

int main(int argc, char **argv)
{
    static char line[4096];
    srand(1);
    if (argc > 1)                                      /* gio bat dau (ms), de thu dong ho quay vong */
        m_now_us = (uint64_t)strtoull(argv[1], NULL, 0) * 1000u;
    setvbuf(stdout, NULL, _IOLBF, 0);
    oled_power_on_reset();
    hud_app_init();
    run_tick();

    while (fgets(line, sizeof(line), stdin)) {
        char *arg = strchr(line, ' ');
        if (arg) *arg++ = 0;
        line[strcspn(line, "\r\n")] = 0;
        if (arg) arg[strcspn(arg, "\r\n")] = 0;

        if (!strcmp(line, "conn")) {
            m_connected = true; hud_app_on_connect(); run_tick();
        } else if (!strcmp(line, "disc")) {
            m_connected = false; hud_app_on_disconnect(); run_tick();
        } else if (!strcmp(line, "rx") && arg) {
            uint8_t pkt[64]; int n = 0;
            for (char *p = arg; p[0] && p[1] && n < (int)sizeof(pkt); p += 2) {
                int hi = hexval(p[0]), lo = hexval(p[1]);
                if (hi < 0 || lo < 0) break;
                pkt[n++] = (uint8_t)(hi << 4 | lo);
            }
            hud_app_on_rx(pkt, (uint8_t)n);
            run_tick();
        } else if (!strcmp(line, "tick") && arg) {
            uint64_t end = m_now_us + (uint64_t)strtoul(arg, NULL, 10) * 1000u;
            while (m_now_us < end) {
                uint64_t step = end - m_now_us;
                if (step > HUD_ANIM_STEP_MS * 1000u) step = HUD_ANIM_STEP_MS * 1000u;
                m_now_us += step;
                run_tick();
            }
        } else if (!strcmp(line, "fb")) {
            print_fb();
        } else if (!strcmp(line, "stats")) {
            hud_app_stats_t s;
            hud_app_get_stats(&s);
            printf("stats now_ms=%u connected=%d screen=%u test=%u oled_ok=%d rx_ok=%u rx_err=%u "
                   "oled_err=%u flush_ms_max=%u frames=%u tx_pkts=%lu oled_writes=%lu oled_bytes=%lu "
                   "oled_unknown_cmds=%lu oled_recovers=%lu panel_on=%d contrast=%u\n",
                   hud_port_millis(), s.connected, s.screen, s.test_mode, s.oled_ok, s.rx_ok, s.rx_errors,
                   s.oled_errors, s.flush_ms_max, (unsigned)s.frames, m_tx_count, o.writes, o.bytes,
                   o.unknown_cmds, o.recovers, (o.on && o.pump) ? 1 : 0, (unsigned)o.contrast);
        } else if (!strcmp(line, "txbusy") && arg) {
            m_tx_busy = atoi(arg);
        } else if (!strcmp(line, "oledfail") && arg) {
            m_oled_fail = atoi(arg);
        } else if (!strcmp(line, "oledreset")) {
            oled_power_on_reset();
        } else if (!strcmp(line, "quit")) {
            break;
        } else {
            printf("err unknown\n");
        }
        printf("ok\n");
        fflush(stdout);
    }
    return 0;
}
