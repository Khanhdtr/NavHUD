#include <string.h>
#include "hud_model.h"
#include "hud_proto.h"

void hud_utf8_copy(char *dst, uint16_t dst_size, const uint8_t *src, uint16_t src_len)
{
    uint16_t n = src_len;
    if (dst_size == 0) return;
    if (n > (uint16_t)(dst_size - 1)) {
        n = (uint16_t)(dst_size - 1);
        /* lui ve dau ky tu neu dang cat giua mot ky tu nhieu byte */
        while (n > 0 && (src[n] & 0xC0) == 0x80) n--;
    }
    /* khong chep byte 0 nam giua chuoi */
    uint16_t i;
    for (i = 0; i < n && src[i] != 0; i++) dst[i] = (char)src[i];
    dst[i] = 0;
}

void hud_model_init(hud_model_t *m)
{
    memset(m, 0, sizeof(*m));
    m->nav.speed = -1;
}

void hud_model_clear_nav(hud_model_t *m)
{
    int16_t speed = m->nav.speed;
    memset(&m->nav, 0, sizeof(m->nav));
    m->nav.speed = speed;
}

bool hud_model_set_nav(hud_model_t *m, const uint8_t *tlv, uint16_t len)
{
    hud_nav_t n;
    memset(&n, 0, sizeof(n));
    n.active = true;
    n.speed = m->nav.speed;

    uint16_t i = 0;
    while ((uint32_t)i + 2 <= len) {
        uint8_t tag = tlv[i];
        uint8_t l   = tlv[i + 1];
        const uint8_t *v = tlv + i + 2;
        if ((uint32_t)i + 2 + l > len) break;      /* TLV cut: dung lai */
        switch (tag) {
            case HUD_TAG_DIST:  hud_utf8_copy(n.dist,  sizeof(n.dist),  v, l); break;
            case HUD_TAG_ROAD:  hud_utf8_copy(n.road,  sizeof(n.road),  v, l); break;
            case HUD_TAG_DESC:  hud_utf8_copy(n.desc,  sizeof(n.desc),  v, l); break;
            case HUD_TAG_ETE:   hud_utf8_copy(n.ete,   sizeof(n.ete),   v, l); break;
            case HUD_TAG_TOTAL: hud_utf8_copy(n.total, sizeof(n.total), v, l); break;
            case HUD_TAG_ETA:   hud_utf8_copy(n.eta,   sizeof(n.eta),   v, l); break;
            case HUD_TAG_ICON:
                if (l == 4) {
                    n.icon_hash = (uint32_t)v[0] | ((uint32_t)v[1] << 8)
                                | ((uint32_t)v[2] << 16) | ((uint32_t)v[3] << 24);
                    n.has_icon = true;
                }
                break;
            default: break;                        /* tag la: bo qua de tuong thich ve sau */
        }
        i = (uint16_t)(i + 2 + l);
    }

    if (memcmp(&n, &m->nav, sizeof(n)) == 0)
        return false;
    m->nav = n;
    return true;
}

bool hud_model_set_speed(hud_model_t *m, uint8_t kmh)
{
    int16_t s = (kmh == 0xFF) ? (int16_t)-1 : (int16_t)kmh;
    if (s == m->nav.speed) return false;
    m->nav.speed = s;
    return true;
}

const uint8_t *hud_model_find_icon(hud_model_t *m, uint32_t hash)
{
    for (uint8_t i = 0; i < HUD_ICON_SLOTS; i++) {
        if (m->icon[i].used && m->icon[i].hash == hash) {
            m->icon[i].stamp = ++m->stamp;
            return m->icon[i].bits;
        }
    }
    return NULL;
}

bool hud_model_store_icon(hud_model_t *m, const uint8_t *p, uint16_t len)
{
    if (len < 6) return false;
    uint32_t hash = (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
    uint8_t w = p[4], h = p[5];
    if (w != HUD_ICON_W || h != HUD_ICON_H) return false;
    if (len != (uint16_t)(6 + HUD_ICON_BYTES)) return false;

    uint8_t slot = 0;
    bool found = false;
    for (uint8_t i = 0; i < HUD_ICON_SLOTS && !found; i++)
        if (m->icon[i].used && m->icon[i].hash == hash) { slot = i; found = true; }
    for (uint8_t i = 0; i < HUD_ICON_SLOTS && !found; i++)
        if (!m->icon[i].used) { slot = i; found = true; }
    if (!found) {
        /* day: thay o lau khong dung nhat (so sanh co tinh den tran so) */
        uint16_t best = 0;
        for (uint8_t i = 0; i < HUD_ICON_SLOTS; i++) {
            uint16_t age = (uint16_t)(m->stamp - m->icon[i].stamp);
            if (age >= best) { best = age; slot = i; }
        }
    }
    m->icon[slot].used = true;
    m->icon[slot].hash = hash;
    m->icon[slot].stamp = ++m->stamp;
    memcpy(m->icon[slot].bits, p + 6, HUD_ICON_BYTES);
    return true;
}
