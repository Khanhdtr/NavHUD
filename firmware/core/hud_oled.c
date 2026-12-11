#include "hud_oled.h"
#include "hud_port.h"
#include "hud_config.h"

#define CTRL_CMD   0x00
#define CTRL_DATA  0x40
#define PAGES      8
#define COLS       128

#if HUD_OLED_SH1106
#define COL_OFFSET 2
#else
#define COL_OFFSET 0
#endif

static bool     m_ok;
static bool     m_power = true;
static uint8_t  m_contrast = HUD_CONTRAST_DEFAULT;
static uint16_t m_errors;
static uint32_t m_hash[PAGES];
static uint8_t  m_hash_valid;                  /* bit i = trang i da gui dung noi dung hash */

static const uint8_t m_config[] = {
    0xD5, 0x80,             /* tan so quet */
    0xA8, 0x3F,             /* 64 dong */
    0xD3, 0x00,             /* khong lech dong */
    0x40,                   /* dong bat dau = 0 */
#if HUD_OLED_SH1106
    0xAD, 0x8B,             /* bat bo tang ap trong (SH1106) */
#else
    0x8D, 0x14,             /* bat bo tang ap trong (SSD1306) */
    0x20, 0x02,             /* dia chi theo trang */
    0x2E,                   /* tat cuon */
#endif
#if HUD_OLED_ROTATE_180
    0xA0, 0xC0,
#else
    0xA1, 0xC8,
#endif
    0xDA, 0x12,             /* cau hinh chan COM */
    0xD9, 0xF1,             /* thoi gian nap truoc */
    0xDB, 0x40,             /* muc VCOMH */
    0xA4,                   /* hien theo bo nho */
    0xA6,                   /* khong dao mau */
};

static bool cmd(const uint8_t *c, uint16_t n)
{
    if (!hud_port_oled_write(CTRL_CMD, c, n)) {
        if (m_errors != 0xFFFF) m_errors++;
        m_ok = false;
        return false;
    }
    return true;
}

static bool send_state(void)
{
    uint8_t c[3];
    c[0] = 0x81; c[1] = m_contrast;
    c[2] = m_power ? 0xAF : 0xAE;
    return cmd(c, 3);
}

bool hud_oled_init(void)
{
    static const uint8_t off = 0xAE;
    m_hash_valid = 0;
    m_ok = true;
    if (!cmd(&off, 1)) return false;
    if (!cmd(m_config, sizeof(m_config))) return false;
    return send_state();
}

bool hud_oled_reconfig(void)
{
    if (!m_ok) return false;
    if (!cmd(m_config, sizeof(m_config))) return false;
    return send_state();
}

bool hud_oled_ok(void)          { return m_ok; }
uint16_t hud_oled_errors(void)  { return m_errors; }

void hud_oled_set_contrast(uint8_t c)
{
    if (c == m_contrast) return;
    m_contrast = c;
    if (m_ok) send_state();
}

void hud_oled_set_power(bool on)
{
    if (on == m_power) return;
    m_power = on;
    if (m_ok) send_state();
}

static uint32_t page_hash(const uint8_t *p)
{
    uint32_t h = 5381;
    for (uint8_t i = 0; i < COLS; i++)
        h = ((h << 5) + h) ^ p[i];
    return h;
}

bool hud_oled_flush(const uint8_t *fb, bool force_all)
{
    if (!m_ok) return false;
    for (uint8_t page = 0; page < PAGES; page++) {
        const uint8_t *p = fb + (uint16_t)page * COLS;
        uint32_t h = page_hash(p);
        uint8_t bit = (uint8_t)(1u << page);
        if (!force_all && (m_hash_valid & bit) && m_hash[page] == h)
            continue;
        uint8_t pos[3];
        pos[0] = (uint8_t)(0xB0 | page);
        pos[1] = (uint8_t)(0x00 | (COL_OFFSET & 0x0F));
        pos[2] = (uint8_t)(0x10 | (COL_OFFSET >> 4));
        m_hash_valid &= (uint8_t)~bit;
        if (!cmd(pos, 3)) return false;
        if (!hud_port_oled_write(CTRL_DATA, p, COLS)) {
            if (m_errors != 0xFFFF) m_errors++;
            m_ok = false;
            return false;
        }
        m_hash[page] = h;
        m_hash_valid |= bit;
    }
    return true;
}
