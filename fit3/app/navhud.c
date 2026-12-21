/* SPDX-License-Identifier: Apache-2.0 */
/* navhud.c: NavHUD tren Galaxy Fit3 (SM-R390, R390XXU0AZA3), mot app .f3x cho Application Hub cua fit3-toolkit.
 *
 * Hien dung noi dung cua hop OLED: mui ten re, khoang cach, ten duong, mo ta, thoi gian con lai, quang duong, gio den, toc do.
 * Du lieu den tu app dien thoai NavHUD qua duong BLE cua Galaxy Wearable: dien thoai ghi mot khung len dich vu 25 (firmware bo qua,
 * nhung giu lai trong RAM vai giay), app nay quet RAM moi 100 ms tim dau hieu "NHD1" (docs/ble.md cua toolkit: mot meo, khong phai API).
 *
 * Ban tin trong RAM:  'N' 'H' 'D' '1'  seq u16  TYPE u8  LEN u16  PAYLOAD[LEN]  CRC16 u16   (so nho truoc; CRC16-CCITT-FALSE tren TYPE..PAYLOAD,
 * giong lop ban tin cua firmware ESP32). TYPE va TLV giong hud_proto.h; them 0x21 ICON_PART vi mot khung chi cho ~240 byte.
 *
 * Khi mo app: man hinh giu sang, moi 100 ms quet RAM. Roi app (vuot ve, nut ben) la host huy app: khong co gi chay nen.
 * Quy tac cua toolkit: khong bien toan cuc, khong libc, trang thai nam trong khoi app_malloc. */
#include "ui.h"
#include "gen/num.h"
#include "gen/txt.h"

/* ham firmware ngoai ui.h (docs/details.md muc 4, docs/symbols.csv) */
#define screen_keep_on()              F(0x2c224f2c, void, (void))()                              /* goi moi nhip: dat lai dong ho tat man hinh (wm_touch_keepalive) */
/* wm_touch_keepalive chi co tac dung khi wm+0xb6 == 0; sau mot luc khong cham that firmware dat co do va man hinh tat sau 4 s du app goi deu
 * (thay tren dong ho 2026-12-21). wm_set_screen_off_disabled(1) tat han co che tat man hinh; phai tra ve 0 khi thoat app. */
#define screen_off_disabled(on)       F(0x2c224d60, void, (int))(on)
/* Khong dung che do cat chu bang "..." (lv_label_set_long_mode DOT): voi chuoi ngan hon 3 ky tu, vong lap tim cho dat dau cham cua LVGL nay chay lui qua dau chuoi
 * (thay tren emulator); tren vong se treo giao dien. Nhan dat kich thuoc co dinh, chu thua bi cat o mep khung. */

/* giao thuc (giong firmware/core/hud_proto.h) */
#define MSG_NAV        0x10
#define MSG_NAV_CLEAR  0x11
#define MSG_SPEED      0x12
#define MSG_ICON_PART  0x21            /* hash u32, w u8, h u8, part u8, nparts u8, bits[144] */
#define TAG_DIST 1
#define TAG_ROAD 2
#define TAG_DESC 3
#define TAG_ETE 4
#define TAG_TOTAL 5
#define TAG_ETA 6
#define TAG_ICON 7

#define ICON_W 48
#define ICON_H 48
#define ICON_BYTES 288
#define ICON_PART_BYTES 144
#define ICON_PARTS 2
#define ICON_SLOTS 4
#define BIG_W 144
#define BIG_ROW 18                     /* byte moi hang anh 144 px, 1 bit/diem */
#define BIG_BYTES (8 + BIG_W * BIG_ROW)  /* bang mau 2 x 4 byte + diem anh */
#define IMG_CF_I1(w, h) (7u | ((u32)(w) << 10) | ((u32)(h) << 21))   /* LV_IMG_CF_INDEXED_1BIT */

/* vung RAM quet (docs/ble.md): heap cua ngan xep Bluetooth, va 64 kB heap quanh khoi trang thai cua app */
#define BT_HEAP_LO 0x2011e2f4u
#define BT_HEAP_HI 0x2011ee00u
#define APP_SCAN_HALF 0x8000u
#define RAM_LO 0x20000000u
#define RAM_HI 0x20800000u
#define MARK_XOR 0x5a5a5a5au           /* "NHD1" = 0x3144484e, luu dang XOR de chuoi dau hieu khong nam trong code (quet se thay chinh minh) */
#define MARK_KEY (0x3144484eu ^ MARK_XOR)

#define MAX_PAYLOAD 240
#define SCAN_MS 100
#define RENDER_MS 1000
#define PHONE_LOST_MS 30000            /* khong co ban tin: bao mat lien lac */
#define SEQ_RESET_MS 15000             /* khong co ban tin lau: chap nhan lai moi so thu tu (dien thoai khoi dong lai) */
#define RING 32

#define STR_DIST 40                   /* "450 m", hoac mot cau ("Đang bắt đầu chỉ đường") */
#define STR_ROAD 64
#define STR_DESC 32
#define STR_ETE 16
#define STR_TOTAL 16
#define STR_ETA 8

typedef struct { u8 used, parts, pad[2]; u32 hash, stamp; u8 bits[ICON_BYTES]; } IconSlot;

typedef struct {
    lv_timer_t *timer;                                            /* truong dau tien: bo thu tren PC tim timer o day */
    /* chi duong */
    u8 active, has_icon, dirty, pad0; i32 speed; u32 icon_hash;
    char dist[STR_DIST], road[STR_ROAD], desc[STR_DESC], ete[STR_ETE], total[STR_TOTAL], eta[STR_ETA];
    /* anh mui ten */
    IconSlot icon[ICON_SLOTS]; u32 stamp;
    Icon dsc; u8 big[BIG_BYTES]; u32 shown_hash; u8 shown, pad1[3];
    /* nhan tu dien thoai */
    u16 top_seq; u8 have_seq, ring_pos; u32 seen_mask, phone_ms, last_render;
    u32 ring[RING];                                               /* (seq << 16 | crc) cua 32 ban tin da nhan: ban sao cu con nam trong RAM bi loai */
    u32 prev_sig, n_msg, n_bad;
    /* widget va noi dung dang hien (set_txt chi cham vao nhan khi chu doi) */
    lv_obj_t *l_msg1, *l_msg2, *img, *l_dist, *l_unit, *l_road, *l_warn;
    char t_msg1[TXT_MAX], t_msg2[TXT_MAX], t_dist[TXT_MAX], t_unit[TXT_MAX], t_road[STR_DIST + STR_ROAD + 8], t_warn[TXT_MAX + 8];
} Nav;

/* ---- tien ich ---- */
static u16 crc16(const u8 *p, u32 n) {
    u16 c = 0xffff;
    while (n--) { c ^= (u16)(*p++ << 8); for (int k = 0; k < 8; k++) c = (u16)((c & 0x8000) ? (c << 1) ^ 0x1021 : (c << 1)); }
    return c;
}
/* Ky tu co trong phong FONT_TXT? Doc bang cmap cua chinh phong (mkfont.py: loai 2 = day lien tuc, loai 3 = danh sach offset).
 * Bat buoc: phong khong co fallback, LVGL cua firmware gap ky tu thieu se nhay qua con tro 0 (thay tren emulator voi dau "…"). */
static int has_glyph(u32 cp) {
    for (u32 c = 0; c < sizeof F3F_TXT_cmap / sizeof F3F_TXT_cmap[0]; c++) {
        const lv_font_fmt_txt_cmap_t *m = &F3F_TXT_cmap[c];
        if (cp < m->range_start) continue;
        u32 off = cp - m->range_start;
        if (m->type == 2) { if (off <= m->range_length) return 1; }
        else if (m->type == 3) { for (u32 i = 0; i < m->list_length; i++) if (m->unicode_list[i] == off) return 1; }
    }
    return 0;
}
/* thay moi ky tu khong co trong phong bang '?', tai cho (chuoi chi ngan di) */
static void sanitize(char *s) {
    char *w = s;
    while (*s) {
        u8 b = (u8)*s; u32 n = b < 0x80 ? 1 : (b >> 5) == 6 ? 2 : (b >> 4) == 14 ? 3 : 4, cp = n == 1 ? b : n == 2 ? b & 0x1f : n == 3 ? b & 0x0f : b & 0x07;
        u32 k; for (k = 1; k < n && (s[k] & 0xC0) == 0x80; k++) cp = cp << 6 | (s[k] & 0x3f);
        if (k == n && n < 4 && has_glyph(cp)) { while (n--) *w++ = *s++; }
        else { *w++ = '?'; s += k; }
    }
    *w = 0;
}
/* chep UTF-8, cat dung ranh ky tu, luon ket thuc bang 0 (giong hud_utf8_copy cua ESP32), roi loc ky tu khong co trong phong */
static void utf8_copy(char *dst, u32 dst_size, const u8 *src, u32 n) {
    if (n > dst_size - 1) { n = dst_size - 1; while (n > 0 && (src[n] & 0xC0) == 0x80) n--; }
    u32 i; for (i = 0; i < n && src[i]; i++) dst[i] = (char)src[i];
    dst[i] = 0; sanitize(dst);
}
static u32 str_hash(const char *s) { u32 h = 2166136261u; while (*s) { h ^= (u8)*s++; h *= 16777619u; } return h; }
static int str_eq(const char *a, const char *b) { while (*a && *a == *b) { a++; b++; } return *a == *b; }
/* nhan dai hon TXT_MAX: bo nho rieng, chi dat lai khi doi */
static void set_txtn(lv_obj_t *lab, char *cache, u32 n, const char *t) {
    if (str_eq(cache, t)) return;
    u32 i; for (i = 0; i < n - 1 && t[i]; i++) cache[i] = t[i];
    while (i > 0 && (t[i] != 0) && ((u8)t[i] & 0xC0) == 0x80) i--;         /* khong cat giua mot ky tu */
    cache[i] = 0; lv_label_set_text(lab, cache);
}
static void show(lv_obj_t *o, int on) { if (on) lv_obj_clear_flag(o, FL_HIDDEN); else lv_obj_add_flag(o, FL_HIDDEN); }
static lv_obj_t *mk_lab(lv_obj_t *parent, i32 x, i32 y, const void *font, u16 color, const char *text) {
    lv_obj_t *l = lv_label_create(parent);
    lv_obj_set_pos(l, x, y); set_text_color(l, color); lv_label_set_text(l, text); set_text_font(l, font);
    return l;
}
/* nhan trong khung co dinh w x h: chu xuong dong trong khung, phan thua bi cat o mep */
static lv_obj_t *mk_box_text(lv_obj_t *parent, i32 x, i32 y, i32 w, i32 h, const void *font, u16 color, u32 align) {
    lv_obj_t *l = mk_text(parent, x, y, w, font, color, align, "");
    lv_obj_set_size(l, w, h);
    return l;
}

/* ---- anh mui ten ---- */
static IconSlot *icon_find(Nav *s, u32 hash) {
    for (int i = 0; i < ICON_SLOTS; i++) if (s->icon[i].used && s->icon[i].hash == hash) return &s->icon[i];
    return 0;
}
static void icon_part(Nav *s, const u8 *p, u32 len) {
    if (len != 8 + ICON_PART_BYTES) return;
    u32 hash = p[0] | (u32)p[1] << 8 | (u32)p[2] << 16 | (u32)p[3] << 24;
    if (p[4] != ICON_W || p[5] != ICON_H || p[7] != ICON_PARTS || p[6] >= ICON_PARTS) return;
    IconSlot *k = icon_find(s, hash);
    if (!k) {
        for (int i = 0; i < ICON_SLOTS && !k; i++) if (!s->icon[i].used) k = &s->icon[i];
        if (!k) { k = &s->icon[0]; for (int i = 1; i < ICON_SLOTS; i++) if (s->icon[i].stamp < k->stamp) k = &s->icon[i]; }   /* o lau nhat */
        k->used = 1; k->parts = 0; k->hash = hash;
    }
    mcopy(k->bits + p[6] * ICON_PART_BYTES, p + 8, ICON_PART_BYTES);
    k->parts |= (u8)(1u << p[6]); k->stamp = ++s->stamp; s->dirty = 1;
}
/* 48 x 48 -> 144 x 144 (moi diem thanh 3 x 3) vao bo dem anh LVGL: bang mau [trong suot, trang] roi cac hang, bit cao truoc */
static void icon_expand(Nav *s, const u8 *bits) {
    u8 *d = s->big;
    d[0] = d[1] = d[2] = d[3] = 0; d[4] = d[5] = d[6] = d[7] = 255;
    u8 *row = d + 8;
    for (int y = 0; y < ICON_H; y++) {
        fill8(row, 0, BIG_ROW);
        for (int x = 0; x < ICON_W; x++)
            if (bits[y * (ICON_W / 8) + x / 8] & (0x80u >> (x & 7)))
                for (int i = 0; i < 3; i++) { int bx = 3 * x + i; row[bx >> 3] |= (u8)(0x80u >> (bx & 7)); }
        mcopy(row + BIG_ROW, row, BIG_ROW); mcopy(row + 2 * BIG_ROW, row, BIG_ROW); row += 3 * BIG_ROW;
    }
    s->dsc.hdr = IMG_CF_I1(BIG_W, BIG_W); s->dsc.data_size = BIG_BYTES; s->dsc.data = s->big; s->dsc.pad = 0;
}

/* ---- ban tin ---- */
static void nav_parse(Nav *s, const u8 *tlv, u32 len) {
    char dist[STR_DIST], road[STR_ROAD], desc[STR_DESC], ete[STR_ETE], total[STR_TOTAL], eta[STR_ETA]; u32 hash = 0; u8 has = 0;
    dist[0] = road[0] = desc[0] = ete[0] = total[0] = eta[0] = 0;
    for (u32 i = 0; i + 2 <= len;) {
        u8 tag = tlv[i], l = tlv[i + 1]; const u8 *v = tlv + i + 2;
        if (i + 2 + l > len) break;
        switch (tag) {
        case TAG_DIST: utf8_copy(dist, sizeof dist, v, l); break;
        case TAG_ROAD: utf8_copy(road, sizeof road, v, l); break;
        case TAG_DESC: utf8_copy(desc, sizeof desc, v, l); break;
        case TAG_ETE: utf8_copy(ete, sizeof ete, v, l); break;
        case TAG_TOTAL: utf8_copy(total, sizeof total, v, l); break;
        case TAG_ETA: utf8_copy(eta, sizeof eta, v, l); break;
        case TAG_ICON: if (l == 4) { hash = v[0] | (u32)v[1] << 8 | (u32)v[2] << 16 | (u32)v[3] << 24; has = 1; } break;
        default: break;
        }
        i += 2u + l;
    }
    u32 sig = hash ^ str_hash(desc);
    if (!s->active || sig != s->prev_sig) motor_once(1, 1);                   /* huong re moi: rung mot nhip */
    s->prev_sig = sig;
    mcopy(s->dist, dist, sizeof dist); mcopy(s->road, road, sizeof road); mcopy(s->desc, desc, sizeof desc);
    mcopy(s->ete, ete, sizeof ete); mcopy(s->total, total, sizeof total); mcopy(s->eta, eta, sizeof eta);
    s->icon_hash = hash; s->has_icon = has; s->active = 1; s->dirty = 1;
}
static void handle(Nav *s, u8 type, const u8 *p, u32 len) {
    s->n_msg++;
    switch (type) {
    case MSG_NAV: nav_parse(s, p, len); break;
    case MSG_NAV_CLEAR: s->active = 0; s->has_icon = 0; s->dirty = 1; break;
    case MSG_SPEED: if (len >= 1) { s->speed = p[0] == 0xff ? -1 : p[0]; s->dirty = 1; } break;
    case MSG_ICON_PART: icon_part(s, p, len); break;
    default: break;
    }
}
/* so thu tu: nhan moi so chua thay trong cua so 32 so quanh so lon nhat; sau SEQ_RESET_MS im lang thi nhan lai tu dau */
static int seq_accept(Nav *s, u16 seq, u32 now) {
    if (s->have_seq && now - s->phone_ms > SEQ_RESET_MS) s->have_seq = 0;
    if (!s->have_seq) { s->have_seq = 1; s->top_seq = seq; s->seen_mask = 1; return 1; }
    u16 d = (u16)(seq - s->top_seq);
    if (d == 0) return 0;
    if (d < 32768) { s->seen_mask = d >= 32 ? 0 : s->seen_mask << d; s->seen_mask |= 1; s->top_seq = seq; return 1; }
    u16 b = (u16)(s->top_seq - seq);
    if (b >= 32 || (s->seen_mask & (1u << b))) return 0;
    s->seen_mask |= 1u << b; return 1;
}
/* p tro ngay sau dau hieu; end la cuoi vung. Tra ve 1 neu la mot ban tin moi hop le */
static int try_msg(Nav *s, const u8 *p, const u8 *end, u32 now) {
    if (end - p < 7) return 0;
    u16 seq = (u16)(p[0] | p[1] << 8); u8 type = p[2]; u32 len = p[3] | (u32)p[4] << 8;
    if (len > MAX_PAYLOAD || (u32)(end - p) < 7 + len) return 0;
    u16 c = (u16)(p[5 + len] | p[6 + len] << 8);
    if (crc16(p + 2, 3 + len) != c) { s->n_bad++; return 0; }
    u32 key = (u32)seq << 16 | c;
    for (u32 i = 0; i < RING; i++) if (s->ring[i] == key) return 0;       /* da nhan roi (ban sao con trong RAM) */
    if (!seq_accept(s, seq, now)) return 0;
    s->ring[s->ring_pos++ & (RING - 1)] = key; s->phone_ms = now;
    handle(s, type, p + 5, len);
    return 1;
}
static void scan_region(Nav *s, u32 lo, u32 hi, u32 now) {
    volatile u32 key = MARK_KEY; u32 m = key ^ MARK_XOR;
    u8 m0 = (u8)m, m1 = (u8)(m >> 8), m2 = (u8)(m >> 16), m3 = (u8)(m >> 24);
    const u8 *p = (const u8 *)lo, *end = (const u8 *)hi;
    for (; p + 4 <= end; p++)
        if (p[0] == m0 && p[1] == m1 && p[2] == m2 && p[3] == m3) { if (try_msg(s, p + 4, end, now)) p += 6; }
}
static void scan(Nav *s, u32 now) {
    scan_region(s, BT_HEAP_LO, BT_HEAP_HI, now);
    u32 me = (u32)s, lo = (me > RAM_LO + APP_SCAN_HALF ? me - APP_SCAN_HALF : RAM_LO) & ~3u, hi = me + APP_SCAN_HALF;
    if (hi > RAM_HI) hi = RAM_HI;
    /* khoi trang thai cua chinh app chua ban sao payload? Khong: chi chep sau dau hieu, va seq da thay bi bo qua */
    scan_region(s, lo, hi, now);
}

/* ---- ve ---- */
/* Bo cuc giong man hinh OLED: mui ten, khoang cach lon + don vi, mot o chu o duoi (ten duong, khong co thi mo ta).
 * Khong hien toc do, thoi gian con lai, gio den: nguoi dung bo (2026-12-21). */
static int is_num(char c) { return (c >= '0' && c <= '9') || c == ',' || c == '.'; }
static void render(Nav *s, u32 now) {
    int lost = s->have_seq && now - s->phone_ms > PHONE_LOST_MS;
    int seen = s->have_seq && !lost;
    if (!s->active) {
        show(s->l_msg1, 1); show(s->l_msg2, 1); show(s->l_warn, 0);
        set_txt(s->l_msg1, s->t_msg1, seen ? "Đã kết nối" : "NavHUD");
        set_txt(s->l_msg2, s->t_msg2, seen ? "Chưa có chỉ đường" : "Chờ điện thoại…");
        show(s->img, 0); show(s->l_dist, 0); show(s->l_unit, 0); show(s->l_road, 0);
        s->shown = 0; return;
    }
    show(s->l_msg1, 0); show(s->l_msg2, 0);
    show(s->l_warn, lost); if (lost) set_txtn(s->l_warn, s->t_warn, sizeof s->t_warn, "Mất liên lạc");
    /* mui ten */
    IconSlot *k = s->has_icon ? icon_find(s, s->icon_hash) : 0;
    if (k && k->parts == (1u << ICON_PARTS) - 1) {
        if (!s->shown || s->shown_hash != k->hash) { icon_expand(s, k->bits); lv_img_set_src(s->img, &s->dsc); s->shown = 1; s->shown_hash = k->hash; }
        show(s->img, 1);
    } else { show(s->img, 0); s->shown = 0; }
    /* khoang cach: so lon + don vi; chuoi khong phai so ("Đang bắt đầu…") thi xuong o chu duoi */
    char num[STR_DIST]; u32 i = 0; const char *d = s->dist;
    while (d[i] && i < sizeof num - 1 && is_num(d[i])) { num[i] = d[i]; i++; }
    num[i] = 0;
    const char *unit = d + i;
    for (;;) { if (unit[0] == ' ') unit++; else if ((u8)unit[0] == 0xC2 && (u8)unit[1] == 0xA0) unit += 2; else break; }
    int numeric = i > 0 && !is_num(d[i]);
    if (numeric) {
        set_txt(s->l_dist, s->t_dist, num); set_txt(s->l_unit, s->t_unit, unit);
        lv_obj_update_layout(s->l_dist); lv_obj_align_to(s->l_unit, s->l_dist, ALIGN_OUT_RIGHT_MID, 8, 26);
        show(s->l_dist, 1); show(s->l_unit, unit[0] != 0);
    } else { show(s->l_dist, 0); show(s->l_unit, 0); }
    /* o chu duoi: ten duong, khong co thi mo ta; chuoi khoang cach khong phai so dung truoc, ten duong xuong dong */
    char b[STR_DIST + STR_ROAD + 8]; char *e = b; *e = 0;
    const char *line = s->road[0] ? s->road : s->desc;
    if (!numeric && d[0]) { e = put(e, d); if (line[0]) e = put(e, "\n"); }
    e = put(e, line);
    set_txtn(s->l_road, s->t_road, sizeof s->t_road, b); show(s->l_road, b[0] != 0);
}

/* ---- vong doi ---- */
static void on_tick(lv_timer_t *t) {
    Nav *s = (Nav *)timer_user_data(t); u32 now = lv_tick_get();
    screen_keep_on();
    scan(s, now);
    if (s->dirty || now - s->last_render >= RENDER_MS) { s->dirty = 0; s->last_render = now; render(s, now); }
}
static void *nav_create(lv_obj_t *root) {
    Nav *s = (Nav *)app_malloc(sizeof(Nav)); if (!s) return 0;
    fill8(s, 0, sizeof(Nav)); s->speed = -1;
    s->l_warn = mk_box_text(root, 0, 2, SCREEN_W, 30, &FONT_TXT, C_WARN, ALIGN_CENTER);
    s->img = lv_img_create(root); lv_obj_set_pos(s->img, (SCREEN_W - BIG_W) / 2, 14);          /* 14..158 */
    s->l_dist = mk_lab(root, 12, 164, &FONT_NUM, C_WHITE, "");                                    /* so 110 px: 164..~292 */
    s->l_unit = mk_lab(root, 180, 240, &FONT_TXT, C_WHITE, "");
    s->l_road = mk_box_text(root, 10, 294, SCREEN_W - 20, 108, &FONT_TXT, C_WHITE, ALIGN_LEFT);  /* 3 dong */
    s->l_msg1 = mk_box_text(root, 0, 150, SCREEN_W, 34, &FONT_TXT, C_WHITE, ALIGN_CENTER);
    s->l_msg2 = mk_box_text(root, 0, 192, SCREEN_W, 34, &FONT_TXT, C_MUTED, ALIGN_CENTER);
    render(s, lv_tick_get());
    screen_off_disabled(1);
    s->timer = lv_timer_create(on_tick, SCAN_MS, s);
    return s;
}
static int nav_back(void *st) { (void)st; return 0; }
static void nav_destroy(void *st) { Nav *s = (Nav *)st; screen_off_disabled(0); if (s->timer) lv_timer_del(s->timer); s->timer = 0; app_free(s); }
APP_EXPORT(navhud, "NavHUD", 0, nav_create, nav_back, nav_destroy)
