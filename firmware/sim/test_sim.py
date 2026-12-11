"""Kiem thu toan bo firmware tren bo gia lap: bat tay, echo, hien thi, mat goi, loi man hinh, chay lau.
Chay:  ../tools/venv/bin/python sim/test_sim.py   (can build/hudsim)"""
import glob
import json
import os
import random
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from PIL import Image
from hudsim import HudSim
from hudproto import *

HERE = os.path.dirname(os.path.abspath(__file__))
SAMPLE = os.path.join(HERE, "..", "..", "logs-sample", "logs")
ICON_BITS = [icon_bits_from_image(Image.open(f)) for f in sorted(glob.glob(os.path.join(SAMPLE, "icons", "*.png")))]

results = []


def case(fn):
    try:
        fn()
        results.append((fn.__name__, True, ""))
        print("  dat   ", fn.__name__)
    except AssertionError as e:
        results.append((fn.__name__, False, str(e)))
        print("  HONG  ", fn.__name__, "-", e)
    return fn


def pixels(sim):
    return sim.screenshot().tobytes()


def lit(sim):
    return sum(bin(b).count("1") for b in pixels(sim))


def icon_region(sim):
    """Vung 48x48 goc trai tren, dang 1 bit moi diem, de so voi anh da gui."""
    im = sim.screenshot()
    px = im.load()
    out = bytearray(288)
    for y in range(48):
        for x in range(48):
            if px[x, y]:
                out[y * 6 + x // 8] |= 0x80 >> (x & 7)
    return bytes(out)


NAV1 = dict(dist="450 m", road="Đ. Số 2", desc="về hướng", ete="57 phút", total="17 km", eta="11:44")


# ---------------------------------------------------------------- giai doan 1-2: ket noi, gui, nhan lai

@case
def gd1_ket_noi_va_bat_tay():
    s = HudSim()
    assert s.stats()["connected"] == 0
    s.connect()
    s.send(MSG_HELLO_REQ)
    s.tick(100)
    h = parse_hello(s.take(MSG_HELLO)[0][1])
    assert h["proto"] == 1 and h["icon_w"] == 48 and h["icon_h"] == 48 and h["max_payload"] == 320, h
    assert h["oled_ok"] == 1 and h["rx_errors"] == 0, h
    s.close()


@case
def gd2_gui_len_va_nhan_lai_dung_noi_dung():
    s = HudSim()
    s.connect()
    rnd = random.Random(1)
    for n in list(range(0, 65)) + [64] * 20:
        data = bytes(rnd.randrange(256) for _ in range(n))
        s.send(MSG_PING, data)
        s.tick(50)
        got = s.take(MSG_PONG)
        assert len(got) == 1 and got[0][1] == data, "sai echo o do dai %d" % n
    assert s.stats()["rx_err"] == 0 and s.ra.errors == 0
    s.close()


@case
def gd2_echo_khi_hang_doi_ble_day():
    s = HudSim()
    s.connect()
    data = bytes(range(60))
    s._cmd("txbusy 7")
    s.send(MSG_PING, data)
    assert not s.take(MSG_PONG)
    s.tick(1000)
    got = s.take(MSG_PONG)
    assert len(got) == 1 and got[0][1] == data
    assert s.ra.errors == 0
    s.close()


@case
def gd2_ngat_ket_noi_giua_chung_khong_de_lai_rac():
    s = HudSim()
    s.connect()
    pk = s.pk.packets(MSG_PING, bytes(60))
    s.send_packet(pk[0])
    s._cmd("txbusy 1000")
    s.send(MSG_PING, b"cu")            # PONG bi ket lai trong may
    s.disconnect()
    s._cmd("txbusy 0")
    s.connect()
    s.tick(500)
    assert not s.take(), "ban tin cu khong duoc gui sang ket noi moi"
    s.send(MSG_PING, b"moi")
    s.tick(50)
    assert s.take(MSG_PONG)[0][1] == b"moi"
    s.close()


# ---------------------------------------------------------------- giai doan 3: man hinh

@case
def gd3_man_hinh_khoi_dong_va_lenh_hop_le():
    s = HudSim()
    st = s.stats()
    assert st["panel_on"] == 1 and st["oled_ok"] == 1 and st["oled_unknown_cmds"] == 0, st
    assert lit(s) > 100, "man hinh cho phai co chu"
    s.close()


@case
def gd3_cac_che_do_thu_man_hinh():
    s = HudSim()
    s.connect()
    s.send(MSG_DISPLAY_TEST, bytes([1])); s.tick(100)
    assert lit(s) == 128 * 64, "sang toan bo"
    s.send(MSG_DISPLAY_TEST, bytes([2])); s.tick(100)
    assert lit(s) == 128 * 64 // 2, "o co"
    s.tick(10000)
    assert lit(s) == 128 * 64, "sau 10 s chuyen sang sang toan bo de xem luu anh"
    s.send(MSG_DISPLAY_TEST, bytes([3])); s.tick(100)
    im = s.screenshot().load()
    assert all(im[x, 0] and im[x, 63] for x in range(128)) and all(im[0, y] and im[127, y] for y in range(64)), "khung vien cham 4 mep"
    seen = set()
    s.send(MSG_DISPLAY_TEST, bytes([4]))
    for _ in range(5):
        s.tick(100); seen.add(pixels(s)); s.tick(2900)
    assert len(seen) == 5, "5 trang mau chu"
    s.send(MSG_DISPLAY_TEST, bytes([5])); s.tick(100)
    r = s.take(MSG_TEST_RESULT)
    assert len(r) == 1 and r[0][1][0] == 5
    frames, ms = int.from_bytes(r[0][1][1:3], "little"), int.from_bytes(r[0][1][3:5], "little")
    assert frames == 100 and 1500 < ms < 4000, (frames, ms)
    print("          toc do ve toan man hinh (chi tinh thoi gian bus I2C 400 kHz): %.1f khung/s, %.1f ms/khung" % (frames * 1000 / ms, ms / frames))
    s.send(MSG_DISPLAY_TEST, bytes([0])); s.tick(100)
    assert s.stats()["test"] == 0
    s.send(MSG_DISPLAY_TEST, bytes([1])); s.tick(121000)
    assert s.stats()["test"] == 0, "tu thoat che do thu sau 2 phut"
    assert s.stats()["oled_unknown_cmds"] == 0
    s.close()


@case
def gd3_chi_gui_phan_thay_doi():
    s = HudSim()
    s.connect()
    s.send(MSG_NAV, nav_payload(**NAV1)); s.tick(200)
    b0 = s.stats()["oled_bytes"]
    s.send(MSG_NAV, nav_payload(**NAV1)); s.tick(200)      # y het: khong ve lai
    assert s.stats()["oled_bytes"] == b0, "noi dung khong doi thi khong ghi man hinh"
    s.send(MSG_NAV, nav_payload(**dict(NAV1, dist="440 m"))); s.tick(200)
    d = s.stats()["oled_bytes"] - b0
    assert 0 < d < 850, "chi doi khoang cach: so lon chiem 6 trong 8 trang, da gui %d byte" % d
    s.close()


@case
def gd3_do_sang_va_tat_man_khi_cho_lau():
    s = HudSim()
    assert s.stats()["contrast"] == 0xCF
    p0 = pixels(s)
    s.tick(61000)
    assert s.stats()["contrast"] == 1, "giam sang sau 60 s cho"
    assert pixels(s) != p0, "chu doi vi tri de chong luu anh"
    s.tick(600000)
    assert s.stats()["panel_on"] == 0, "tat man sau 10 phut khong ket noi"
    s.connect(); s.tick(100)
    st = s.stats()
    assert st["panel_on"] == 1 and st["contrast"] == 0xCF, st
    s.close()


@case
def gd3_loi_bus_va_man_hinh_tu_reset():
    s = HudSim()
    s.connect()
    s.send(MSG_NAV, nav_payload(**NAV1)); s.tick(200)
    ref = pixels(s)
    s._cmd("oledfail 5")
    s.send(MSG_NAV, nav_payload(**dict(NAV1, dist="300 m"))); s.tick(200)
    assert s.stats()["oled_ok"] == 0
    s.tick(8000)
    st = s.stats()
    assert st["oled_ok"] == 1 and st["oled_err"] >= 1 and st["oled_recovers"] >= 2, st
    s.send(MSG_NAV, nav_payload(**NAV1)); s.tick(6000)
    s2 = HudSim(); s2.connect(); s2.send(MSG_NAV, nav_payload(**NAV1)); s2.tick(200 + 200 + 8000 + 6000)
    assert pixels(s) == pixels(s2), "sau khi hoi phuc hinh phai dung"
    # man hinh sut nguon tu reset trong khi chip van chay
    s._cmd("oledreset")
    assert s.stats()["panel_on"] == 0
    s.tick(11000)
    s2.tick(11000)
    assert s.stats()["panel_on"] == 1, "tu bat lai man hinh"
    assert pixels(s) == pixels(s2), "noi dung duoc ve lai day du"
    assert ref
    s.close(); s2.close()


# ---------------------------------------------------------------- giai doan 4: hien thi chi duong

@case
def gd4_hien_chi_duong_va_xin_anh_mui_ten():
    s = HudSim()
    s.connect()
    h = s.add_icon(ICON_BITS[0])
    s.send(MSG_NAV, nav_payload(icon_hash=h, **NAV1))
    s.tick(300)
    assert s.stats()["screen"] == 2
    assert icon_region(s) == ICON_BITS[0], "mui ten hien dung tung diem anh"
    s.send(MSG_NAV, nav_payload(icon_hash=h, **dict(NAV1, dist="400 m")))
    s.tick(300)
    assert len([p for p in s.tx_packets]) > 0 and not s.take(MSG_ICON_REQ)[1:], "anh da co thi khong xin lai"
    s.send(MSG_NAV_CLEAR); s.tick(100)
    assert s.stats()["screen"] == 1
    s.close()


@case
def gd4_chi_hien_huong_khoang_cach_ten_duong():
    s = HudSim()
    s.connect()
    h = s.add_icon(ICON_BITS[0])
    s.send(MSG_NAV, nav_payload(icon_hash=h, **NAV1)); s.tick(300)
    seen = pixels(s)
    s.send(MSG_NAV, nav_payload(icon_hash=h, **dict(NAV1, desc="Lối ra", ete="2 phút", total="900 m", eta="23:59")))
    s.send(MSG_SPEED, bytes([88])); s.tick(300)
    assert pixels(s) == seen, "thoi gian, quang duong con lai, toc do va mo ta khong duoc hien"
    for change in (dict(dist="440 m"), dict(road="Lê Lợi")):
        s.send(MSG_NAV, nav_payload(icon_hash=h, **dict(NAV1, **change))); s.tick(300)
        assert pixels(s) != seen, change
    s.close()


@case
def gd4_xin_lai_anh_khi_dien_thoai_chua_gui():
    s = HudSim()
    s.connect()
    s.auto_icons = False
    h = icon_hash(ICON_BITS[1])
    s.send(MSG_NAV, nav_payload(icon_hash=h, **NAV1))
    s.tick(100)
    r = s.take(MSG_ICON_REQ)
    assert len(r) == 1 and int.from_bytes(r[0][1], "little") == h
    assert icon_region(s) == bytes(288), "chua co anh thi de trong"
    s.tick(1000)
    assert not s.take(MSG_ICON_REQ), "khong hoi don dap"
    s.tick(1500)
    assert len(s.take(MSG_ICON_REQ)) == 1, "hoi lai sau 2 s"
    s.send(MSG_ICON, icon_payload(ICON_BITS[1]), drop=(3,))      # anh bi mat mot goi
    s.tick(2100)
    assert s.stats()["rx_err"] >= 1
    assert len(s.take(MSG_ICON_REQ)) == 1, "anh hong thi hoi lai"
    s.send(MSG_ICON, icon_payload(ICON_BITS[1]))
    s.tick(100)
    assert icon_region(s) == ICON_BITS[1]
    s.tick(5000)
    assert not s.take(MSG_ICON_REQ)
    s.close()


@case
def gd4_bo_dem_anh_day_thi_thay_anh_cu():
    s = HudSim()
    s.connect()
    hs = [s.add_icon(b) for b in ICON_BITS]
    for i, h in enumerate(hs + hs):
        s.send(MSG_NAV, nav_payload(icon_hash=h, **NAV1))
        s.tick(300)
        assert icon_region(s) == ICON_BITS[i % len(hs)], "anh thu %d" % i
    assert s.stats()["rx_err"] == 0
    s.close()


@case
def gd4_ten_duong_dai_chay_ngang():
    s = HudSim()
    s.connect()
    s.send(MSG_NAV, nav_payload("1,2 km", "Cầu vượt Quang Trung 2 / Tô Ký", "", "1 giờ 5 phút", "4,3 km", "11:37"))
    s.tick(200)
    a = pixels(s)
    s.tick(3000)
    b = pixels(s)
    assert a[48 * 16:] != b[48 * 16:], "dong ten duong phai chay"
    assert a[:48 * 16] == b[:48 * 16], "phan mui ten va khoang cach phai dung yen"
    s.close()


@case
def gd4_ngat_ket_noi_thi_xoa_chi_duong():
    s = HudSim()
    s.connect()
    s.send(MSG_NAV, nav_payload(**NAV1)); s.tick(200)
    s.disconnect(); s.tick(100)
    fresh = HudSim(); fresh.tick(100)
    assert s.stats()["screen"] == 0
    s.connect(); s.tick(100)
    assert s.stats()["screen"] == 1, "ket noi lai chua co du lieu thi khong hien chi duong cu"
    s.close(); fresh.close()


# ---------------------------------------------------------------- giai doan 5: do ben

@case
def gd5_rac_va_ban_tin_sai_khong_lam_treo():
    s = HudSim()
    s.connect()
    rnd = random.Random(7)
    for _ in range(3000):
        n = rnd.randrange(0, 21)
        s.send_packet(bytes(rnd.randrange(256) for _ in range(n)))
    for t in (MSG_NAV, MSG_ICON, MSG_SPEED, MSG_DISPLAY_TEST, MSG_SETTINGS, 0x7F):
        for n in (0, 1, 5, 293, 294, 295, 320):
            s.send(t, bytes(rnd.randrange(256) for _ in range(n)))
    s.send(MSG_DISPLAY_TEST, bytes([0])); s.send(MSG_SETTINGS, bytes([0xCF])); s.send(MSG_NAV_CLEAR)
    s.take()
    s.send(MSG_PING, b"con song"); s.tick(100)
    assert s.take(MSG_PONG)[0][1] == b"con song"
    assert s.stats()["oled_unknown_cmds"] == 0
    s.close()


@case
def gd5_dong_ho_quay_vong():
    s = HudSim(start_ms=0xFFFFFFFF - 3000)
    s.connect()
    h = s.add_icon(ICON_BITS[2])
    s.send(MSG_NAV, nav_payload(icon_hash=h, **NAV1)); s.tick(200)
    for i in range(40):
        s.send(MSG_NAV, nav_payload(icon_hash=h, **dict(NAV1, dist="%d m" % (400 - i * 10))))
        s.tick(500)
        s.send(MSG_PING, b"x"); s.tick(50)
        assert s.take(MSG_PONG), "van tra loi khi dong ho quay vong (lan %d)" % i
    assert s.stats()["now_ms"] < 100000, "dong ho da quay vong"
    ref = HudSim(); ref.connect(); hr = ref.add_icon(ICON_BITS[2])
    ref.send(MSG_NAV, nav_payload(icon_hash=hr, **dict(NAV1, dist="10 m"))); ref.tick(300)
    assert icon_region(s) == icon_region(ref)
    assert s.stats()["rx_err"] == 0 and s.stats()["oled_err"] == 0
    s.close(); ref.close()


@case
def gd5_chay_lai_nhat_ky_that_co_mat_goi():
    """Phat lai nhat ky Google Maps that (logs-sample), moi giay mot ban tin, 4 lan lien tiep,
    2% goi bi roi. Hinh cuoi cung phai giong het mot may sach nhan dung ban tin cuoi."""
    rows = []
    for f in sorted(glob.glob(os.path.join(SAMPLE, "parsed_*.jsonl"))):
        for line in open(f, encoding="utf-8"):
            try:
                rows.append(json.loads(line))
            except ValueError:
                pass
    assert len(rows) > 50, "can nhat ky mau"
    known = {}
    for f in glob.glob(os.path.join(SAMPLE, "icons", "*.png")):
        known[os.path.basename(f)[:-4]] = icon_bits_from_image(Image.open(f))
    s = HudSim()
    s.connect()
    rnd = random.Random(3)
    last = None
    sent = dropped = 0
    for rep in range(4):
        for r in rows:
            if r.get("event") == "removed":
                s.send(MSG_NAV_CLEAR); last = None
            else:
                bits = known.get(r.get("iconHash", ""))
                h = s.add_icon(bits) if bits else None
                last = nav_payload(r.get("distToNext", ""), r.get("road", ""), r.get("roadDesc", ""),
                                   r.get("ete", ""), r.get("totalDist", ""), r.get("eta", ""), h)
                drop = tuple(i for i in range(8) if rnd.random() < 0.02)
                dropped += len(drop)
                s.send(MSG_NAV, last, drop=drop)
                s.send(MSG_SPEED, bytes([rnd.randrange(0, 80)]))
            sent += 1
            s.tick(1000)
    st = s.stats()
    assert st["oled_err"] == 0 and st["oled_unknown_cmds"] == 0 and st["oled_ok"] == 1, st
    assert dropped == 0 or st["rx_err"] > 0
    # gui lai ban tin cuoi cho chac, roi so voi may sach
    ref = HudSim(start_ms=st["now_ms"])
    ref.connect()
    ref.icons = dict(s.icons)
    for x in (s, ref):
        if last:
            x.send(MSG_NAV, last)
        x.send(MSG_SPEED, bytes([33]))
    s.tick(5000); ref.tick(5000 + (s.stats()["now_ms"] - ref.stats()["now_ms"]))
    print("          %d ban tin trong %d phut ao, %d goi bi roi, %d loi nhan da duoc phat hien" %
          (sent, st["now_ms"] // 60000, dropped, st["rx_err"]))
    assert icon_region(s) == icon_region(ref), "mui ten sai sau khi chay lau"
    assert pixels(s)[:48 * 16] == pixels(ref)[:48 * 16], "phan tren man hinh sai sau khi chay lau"
    s.close(); ref.close()


@case
def gd5_chay_24_gio_ao():
    s = HudSim()
    s.connect()
    h = s.add_icon(ICON_BITS[0])
    for hour in range(24):
        for k in range(6):
            s.send(MSG_NAV, nav_payload(icon_hash=h, **dict(NAV1, dist="%d m" % (900 - k * 100), eta="%02d:%02d" % (hour, k))))
            s.tick(600000)
    s.send(MSG_PING, b"24h"); s.tick(100)
    assert s.take(MSG_PONG)[0][1] == b"24h"
    st = s.stats()
    assert st["oled_err"] == 0 and st["rx_err"] == 0 and st["oled_unknown_cmds"] == 0 and st["panel_on"] == 1, st
    assert st["now_ms"] >= 24 * 3600 * 1000
    s.close()


bad = [r for r in results if not r[1]]
print("\n%d/%d kich ban dat" % (len(results) - len(bad), len(results)))
sys.exit(1 if bad else 0)
