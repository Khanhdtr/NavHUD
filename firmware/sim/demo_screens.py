"""Xuat anh cac man hinh chinh ra build/screens/ de xem bo cuc."""
import glob
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from PIL import Image
from hudsim import HudSim
from hudproto import *

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(HERE, "..", "build", "screens")
ICONS = sorted(glob.glob(os.path.join(HERE, "..", "..", "logs-sample", "logs", "icons", "*.png")))
os.makedirs(OUT, exist_ok=True)

sim = HudSim()
shot = lambda name: sim.save_png(os.path.join(OUT, name + ".png"))

shot("01_cho_ket_noi")
sim.connect()
sim.send(MSG_HELLO_REQ)
sim.tick(100)
print("HELLO:", parse_hello(sim.take(MSG_HELLO)[0][1]))
shot("02_da_ket_noi")

hashes = [sim.add_icon(icon_bits_from_image(Image.open(f))) for f in ICONS]
sim.send(MSG_NAV, nav_payload("450 m", "Đ. Số 2", "về hướng", "57 phút", "17 km", "11:44", hashes[0]))
sim.send(MSG_SPEED, bytes([42]))
sim.tick(300)
shot("03_chi_duong")
sim.send(MSG_NAV, nav_payload("1,2 km", "Đ. Số 2", "", "", "", "", hashes[0]))
sim.tick(300)
shot("04_khoang_cach_km")

sim.send(MSG_NAV, nav_payload("1,2 km", "Cầu vượt Quang Trung 2 / Tô Ký", "", "1 giờ 5 phút", "4,3 km", "11:37", hashes[1]))
sim.tick(300)
shot("05_ten_duong_dai_dau")
sim.tick(4000)
shot("06_ten_duong_dai_dang_chay")
sim.tick(4000)
shot("07_ten_duong_dai_cuoi")

sim.send(MSG_NAV, nav_payload("", "", "Đang tìm lại tuyến đường", "", "", "", None))
sim.tick(300)
shot("08_khong_ten_duong")

for i, h in enumerate(hashes):
    sim.send(MSG_NAV, nav_payload("%d m" % (50 * (i + 1)), "Lê Văn Duyệt", "Rẽ phải vào", "14 phút", "4,3 km", "11:46", h))
    sim.tick(300)
    shot("10_mui_ten_%d" % i)

for mode, name in ((1, "sang_toan_bo"), (2, "luu_anh"), (3, "khung_vien"), (4, "font_0")):
    sim.send(MSG_DISPLAY_TEST, bytes([mode]))
    sim.tick(200)
    shot("20_thu_%d_%s" % (mode, name))
for page in (1, 2, 3, 4):
    sim.tick(3000)
    shot("20_thu_4_font_%d" % page)
sim.send(MSG_DISPLAY_TEST, bytes([5]))
sim.tick(500)
shot("20_thu_5_ket_qua")
print("TEST_RESULT:", [p.hex() for t, p in sim.take(MSG_TEST_RESULT)])
sim.send(MSG_DISPLAY_TEST, bytes([0]))
sim.tick(100)
print(sim.stats())
sim.close()
print("da luu anh vao", os.path.normpath(OUT))
