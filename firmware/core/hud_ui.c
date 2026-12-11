#include <string.h>
#include "u8g2.h"
#include "hud_ui.h"
#include "hud_fonts.h"
#include "hud_config.h"

/* Bo cuc man hinh chi duong (toa do chua cong do dich chong luu anh):
 *
 *   0         48 51                    125
 *   +----------+  +---------------------+   y 0
 *   |          |  | 450 m   (so lon)    |   dong A, chan chu y=19
 *   | mui ten  |  | ve huong            |   dong B, chan chu y=32
 *   |  48x48   |  | 14 phut      11:46  |   dong C, chan chu y=45 (doi trang voi "4,3 km  42 km/h")
 *   +----------+  +---------------------+   y 47
 *   | D. Le Van Duyet  (chu dam, chay ngang neu dai)  chan chu y=60
 */
#define COL_X          51
#define COL_W          75
#define FULL_W         126
#define BASE_A         19
#define BASE_B         32
#define BASE_C         45
#define BASE_ROAD      60
#define SHIFT_STEPS    4

static u8g2_t  g;
static uint8_t m_fb[HUD_DISPLAY_W * HUD_DISPLAY_H / 8];

static const u8x8_display_info_t m_info = {
    .chip_enable_level = 0, .chip_disable_level = 1,
    .sck_clock_hz = 400000UL, .i2c_bus_clock_100kHz = 4,
    .tile_width = HUD_DISPLAY_W / 8, .tile_height = HUD_DISPLAY_H / 8,
    .pixel_width = HUD_DISPLAY_W, .pixel_height = HUD_DISPLAY_H,
};

/* u8g2 chi ve vao bo dem; viec day ra man hinh do hud_oled dam nhiem. */
static uint8_t display_cb(u8x8_t *u8x8, uint8_t msg, uint8_t arg_int, void *arg_ptr)
{
    (void)arg_int; (void)arg_ptr;
    if (msg == U8X8_MSG_DISPLAY_SETUP_MEMORY)
        u8x8_d_helper_display_setup_memory(u8x8, &m_info);
    return 1;
}

void hud_ui_init(void)
{
    u8g2_SetupDisplay(&g, display_cb, u8x8_dummy_cb, u8x8_dummy_cb, u8x8_dummy_cb);
    u8g2_SetupBuffer(&g, m_fb, HUD_DISPLAY_H / 8, u8g2_ll_hvline_vertical_top_lsb, U8G2_R0);
    u8g2_SetFontMode(&g, 1);
    u8g2_SetDrawColor(&g, 1);
    u8g2_SetBitmapMode(&g, 1);
    u8g2_ClearBuffer(&g);
}

const uint8_t *hud_ui_fb(void) { return m_fb; }

/* ------------------------------------------------------------ tien ich */

static uint16_t sooner(uint16_t a, uint32_t b)
{
    if (b > 60000u) b = 60000u;
    if (b == 0) return a;
    if (a == 0) return (uint16_t)b;
    return a < b ? a : (uint16_t)b;
}

static char *put_u(char *p, uint32_t v)
{
    char tmp[10]; uint8_t n = 0;
    do { tmp[n++] = (char)('0' + v % 10); v /= 10; } while (v);
    while (n) *p++ = tmp[--n];
    *p = 0;
    return p;
}

static char *put_s(char *p, const char *s)
{
    while (*s) *p++ = *s++;
    *p = 0;
    return p;
}

static int16_t text_w(const uint8_t *font, const char *s)
{
    if (!s[0]) return 0;
    u8g2_SetFont(&g, font);
    return (int16_t)u8g2_GetUTF8Width(&g, s);
}

static void text(const uint8_t *font, int16_t x, int16_t y, const char *s)
{
    if (!s[0]) return;
    u8g2_SetFont(&g, font);
    u8g2_DrawUTF8(&g, (u8g2_uint_t)x, (u8g2_uint_t)y, s);
}

/* Ve chu trong khung rong w, phan thua bi cat. */
static void text_clip(const uint8_t *font, int16_t x, int16_t y, int16_t w, const char *s)
{
    if (!s[0]) return;
    u8g2_SetClipWindow(&g, (u8g2_uint_t)x, (u8g2_uint_t)(y - 14), (u8g2_uint_t)(x + w), (u8g2_uint_t)(y + 5));
    text(font, x, y, s);
    u8g2_SetMaxClipWindow(&g);
}

/* Chu dai hon khung thi chay ngang: dung - chay - dung - quay lai. */
static uint16_t marquee(const uint8_t *font, int16_t x, int16_t y, int16_t w, const char *s, uint32_t elapsed)
{
    int16_t tw = text_w(font, s);
    if (tw <= w) {
        text(font, x, y, s);
        return 0;
    }
    uint32_t over     = (uint32_t)(tw - w);
    uint32_t t_scroll = over * 1000u / HUD_MARQUEE_PX_PER_S;
    uint32_t period   = HUD_MARQUEE_PAUSE_MS + t_scroll + HUD_MARQUEE_PAUSE_MS;
    uint32_t e        = elapsed % period;
    uint32_t off, next;
    if (e < HUD_MARQUEE_PAUSE_MS) {
        off = 0; next = HUD_MARQUEE_PAUSE_MS - e;
    } else if (e < HUD_MARQUEE_PAUSE_MS + t_scroll) {
        off = (e - HUD_MARQUEE_PAUSE_MS) * HUD_MARQUEE_PX_PER_S / 1000u; next = HUD_ANIM_STEP_MS;
    } else {
        off = over; next = period - e;
    }
    u8g2_SetClipWindow(&g, (u8g2_uint_t)x, (u8g2_uint_t)(y - 14), (u8g2_uint_t)(x + w), (u8g2_uint_t)(y + 5));
    text(font, (int16_t)(x - (int16_t)off), y, s);
    u8g2_SetMaxClipWindow(&g);
    return sooner(0, next);
}

/* ------------------------------------------------------------ man hinh chi duong */

/* Chep anh mui ten thang vao bo dem (nhanh hon nhieu so voi ve tung diem qua thu vien).
 * Anh: theo hang, bit cao truoc. Bo dem: moi byte la 8 diem doc, bit thap o tren. */
static void blit_icon(int16_t x0, const uint8_t *bits)
{
    for (uint8_t y = 0; y < HUD_ICON_H; y++) {
        uint8_t *row = m_fb + (uint16_t)(y >> 3) * HUD_DISPLAY_W + x0;
        uint8_t mask = (uint8_t)(1u << (y & 7));
        for (uint8_t xb = 0; xb < HUD_ICON_W / 8; xb++) {
            uint8_t b = *bits++;
            if (!b) continue;
            for (uint8_t i = 0; i < 8; i++)
                if (b & (0x80u >> i)) row[xb * 8 + i] |= mask;
        }
    }
}

static bool is_num_char(char c) { return (c >= '0' && c <= '9') || c == ',' || c == '.'; }

static void draw_distance(int16_t x, int16_t w, const char *s)
{
    if (!s[0]) return;
    char num[8];
    uint8_t i = 0;
    while (s[i] && i < sizeof(num) - 1 && is_num_char(s[i])) { num[i] = s[i]; i++; }
    num[i] = 0;
    const char *unit = s + i;
    for (;;) {                                       /* bo khoang trang, ke ca khoang trang khong ngat */
        if (unit[0] == ' ') unit++;
        else if ((uint8_t)unit[0] == 0xC2 && (uint8_t)unit[1] == 0xA0) unit += 2;
        else break;
    }
    if (i > 0 && !is_num_char(s[i])) {
        int16_t wn = text_w(hud_font_num, num);
        int16_t wu = text_w(hud_font_road, unit);
        if (wn + 3 + wu <= w) {
            text(hud_font_num, x, BASE_A, num);
            text(hud_font_road, (int16_t)(x + wn + 3), BASE_A, unit);
            return;
        }
    }
    text_clip(hud_font_road, x, BASE_A - 2, w, s);   /* dang la: ve nguyen chuoi */
}

typedef struct { const char *l, *r; } pair_t;

static uint8_t add_pair(pair_t *pg, uint8_t n, const char *l, const char *r, int16_t w)
{
    bool hl = l[0] != 0, hr = r[0] != 0;
    if (hl && hr) {
        if (text_w(hud_font_small, l) + 4 + text_w(hud_font_small, r) <= w) {
            pg[n].l = l; pg[n].r = r; return (uint8_t)(n + 1);
        }
        pg[n].l = l;  pg[n].r = "";
        pg[n + 1].l = ""; pg[n + 1].r = r;
        return (uint8_t)(n + 2);
    }
    if (hl) { pg[n].l = l; pg[n].r = ""; return (uint8_t)(n + 1); }
    if (hr) { pg[n].l = ""; pg[n].r = r; return (uint8_t)(n + 1); }
    return n;
}

/* Dong C: "thoi gian con lai ... gio den" luan phien voi "quang duong con lai ... toc do". */
static uint16_t draw_info_row(int16_t x, int16_t w, const hud_nav_t *n, uint32_t now)
{
    char spd[12];
    spd[0] = 0;
    if (n->speed >= 0) put_s(put_u(spd, (uint32_t)n->speed), " km/h");

    pair_t pg[4];
    uint8_t np = 0;
    np = add_pair(pg, np, n->ete, n->eta, w);
    np = add_pair(pg, np, n->total, spd, w);
    if (np == 0) return 0;

    uint8_t k = (uint8_t)((now / HUD_PAGE_PERIOD_MS) % np);
    text_clip(hud_font_small, x, BASE_C, w, pg[k].l);
    if (pg[k].r[0]) {
        int16_t wr = text_w(hud_font_small, pg[k].r);
        int16_t xr = (int16_t)(x + w - wr);
        if (xr < x) xr = x;
        text_clip(hud_font_small, xr, BASE_C, (int16_t)(x + w - xr), pg[k].r);
    }
    return np > 1 ? sooner(0, HUD_PAGE_PERIOD_MS - now % HUD_PAGE_PERIOD_MS) : 0;
}

static uint16_t render_nav(const hud_view_t *v)
{
    static const uint8_t shift[SHIFT_STEPS] = { 0, 1, 2, 1 };
    const hud_nav_t *n = v->nav;
    int16_t ox = shift[(v->now_ms / HUD_SHIFT_PERIOD_MS) % SHIFT_STEPS];
    uint16_t next = sooner(0, HUD_SHIFT_PERIOD_MS - v->now_ms % HUD_SHIFT_PERIOD_MS);

    if (v->icon)
        blit_icon(ox, v->icon);

    int16_t x = (int16_t)(ox + COL_X);
    draw_distance(x, COL_W, n->dist);

    /* Khong co ten duong thi dua cau mo ta xuong dong duoi cho de doc. */
    const char *bottom = n->road;
    if (n->road[0]) text_clip(hud_font_small, x, BASE_B, COL_W, n->desc);
    else            bottom = n->desc;

    next = sooner(next, draw_info_row(x, COL_W, n, v->now_ms));
    next = sooner(next, marquee(hud_font_road, ox, BASE_ROAD, FULL_W, bottom, v->now_ms - v->road_ms));
    return next;
}

/* ------------------------------------------------------------ man hinh cho */

/* Hai dong chu, doi vi tri dinh ky de khong luu anh. */
static uint16_t render_message(const hud_view_t *v, const char *l1, const char *l2)
{
    uint32_t el = v->now_ms - v->screen_ms;
    uint32_t k  = el / HUD_SAVER_PERIOD_MS;
    int16_t w1 = text_w(hud_font_road, l1), w2 = text_w(hud_font_small, l2);
    int16_t bw = w1 > w2 ? w1 : w2;
    int16_t bh = 16 + 13;
    int16_t rx = (int16_t)(HUD_DISPLAY_W - bw), ry = (int16_t)(HUD_DISPLAY_H - bh);
    if (rx < 0) rx = 0;
    int16_t x, y;
    if (k == 0) { x = (int16_t)(rx / 2); y = (int16_t)(ry / 2); }
    else        { x = (int16_t)((k * 37u) % (uint32_t)(rx + 1)); y = (int16_t)((k * 23u) % (uint32_t)(ry + 1)); }
    text(hud_font_road, x, (int16_t)(y + 12), l1);
    text(hud_font_small, x, (int16_t)(y + 16 + 11), l2);
    return sooner(0, HUD_SAVER_PERIOD_MS - el % HUD_SAVER_PERIOD_MS);
}

/* ------------------------------------------------------------ thu man hinh */

static void lines_small(const char *a, const char *b, const char *c, const char *d)
{
    text(hud_font_small, 0, 11, a); text(hud_font_small, 0, 24, b);
    text(hud_font_small, 0, 37, c); text(hud_font_small, 0, 50, d);
}

static void lines_road(const char *a, const char *b, const char *c, const char *d)
{
    text(hud_font_road, 0, 12, a); text(hud_font_road, 0, 28, b);
    text(hud_font_road, 0, 44, c); text(hud_font_road, 0, 60, d);
}

static uint16_t render_test(const hud_view_t *v)
{
    uint32_t el = v->now_ms - v->screen_ms;
    char buf[24];

    switch (v->test_mode) {
    case HUD_TEST_ALL_ON:
        u8g2_DrawBox(&g, 0, 0, HUD_DISPLAY_W, HUD_DISPLAY_H);
        return 0;

    case HUD_TEST_RETAIN: {
        uint32_t e = el % 15000u;
        if (e < 10000u) {
            for (uint8_t r = 0; r < 4; r++)
                for (uint8_t c = 0; c < 8; c++)
                    if ((r + c) & 1) u8g2_DrawBox(&g, (u8g2_uint_t)(c * 16), (u8g2_uint_t)(r * 16), 16, 16);
            return sooner(0, 10000u - e);
        }
        u8g2_DrawBox(&g, 0, 0, HUD_DISPLAY_W, HUD_DISPLAY_H);
        return sooner(0, 15000u - e);
    }

    case HUD_TEST_FRAME:
        u8g2_DrawFrame(&g, 0, 0, HUD_DISPLAY_W, HUD_DISPLAY_H);
        u8g2_DrawFrame(&g, 2, 2, HUD_DISPLAY_W - 4, HUD_DISPLAY_H - 4);
        u8g2_DrawHLine(&g, 54, 32, 20);
        u8g2_DrawVLine(&g, 64, 22, 20);
        text(hud_font_small, 6, 15, "128x64");
        text(hud_font_small, 6, 57, "1");
        text(hud_font_small, 116, 15, "2");
        text(hud_font_small, 116, 57, "3");
        return 0;

    case HUD_TEST_FONT:
        switch ((el / 3000u) % 4u) {
        case 0: lines_small("ÀÁẢÃẠ ĂẮẰẲẴẶ ÂẤẦẨẪẬ", "àáảãạ ăắằẳẵặ âấầẩẫậ",
                            "đĐ èéẻẽẹ êếềểễệ ìíỉĩị", "òóỏõọ ôốồổỗộ ơớờởỡợ"); break;
        case 1: lines_small("ùúủũụ ưứừửữự ỳýỷỹỵ", "0123456789 km/h · ,.:",
                            "Rẽ trái vào Đ. Số 2", "về hướng Lê Văn Duyệt"); break;
        case 2: lines_road("Đường Nguyễn Huệ", "Xa lộ Hà Nội",
                           "ẮẰẲẴẶ ẾỀỂỄỆ ỐỒỔ", "ứừửữự ỡợ ỳỷỹỵ đ"); break;
        default:
            text(hud_font_num, 0, 20, "01234");  text(hud_font_road, 72, 20, "km");
            text(hud_font_num, 0, 42, "56789");  text(hud_font_road, 72, 42, "m");
            text(hud_font_num, 0, 63, "1,2 3.4");
            break;
        }
        return sooner(0, 3000u - el % 3000u);

    case HUD_TEST_ANIM: {
        uint16_t f = v->test_frame;
        if (v->test_fps_x10) {                        /* da do xong: hien ket qua */
            char *p = put_u(buf, v->test_fps_x10 / 10u);
            p = put_s(p, ",");
            p = put_u(p, v->test_fps_x10 % 10u);
            put_s(p, " khung/s");
            text(hud_font_road, 8, 28, buf);
            p = put_u(buf, 10000u / v->test_fps_x10);
            put_s(p, " ms/khung");
            text(hud_font_small, 8, 46, buf);
            return 0;
        }
        u8g2_DrawBox(&g, (u8g2_uint_t)((f * 4u) % 124u), 0, 4, HUD_DISPLAY_H);
        uint16_t bx = (uint16_t)((f * 3u) % 224u), by = (uint16_t)((f * 2u) % 96u);
        if (bx > 112) bx = (uint16_t)(224 - bx);
        if (by > 48)  by = (uint16_t)(96 - by);
        u8g2_DrawFrame(&g, bx, by, 16, 16);
        put_u(buf, f);
        text(hud_font_road, 52, 38, buf);
        return HUD_ANIM_STEP_MS;
    }

    default:
        return 0;
    }
}

/* ------------------------------------------------------------ */

uint16_t hud_ui_render(const hud_view_t *v)
{
    u8g2_ClearBuffer(&g);
    u8g2_SetMaxClipWindow(&g);
    switch (v->screen) {
    case HUD_SCREEN_NAV:  return render_nav(v);
    case HUD_SCREEN_TEST: return render_test(v);
    case HUD_SCREEN_IDLE: return render_message(v, "Đã kết nối", "Chưa có chỉ đường");
    default:              return render_message(v, "NavHUD", "Chờ kết nối...");
    }
}
