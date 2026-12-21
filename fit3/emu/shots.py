"""shots.py: chay app NavHUD (app/navhud.c) tren ma firmware that cua Fit3 trong emulator cua fit3-toolkit, bom ban tin vao vung RAM ma app quet,
kiem tra noi dung cac nhan va chup man hinh PNG (LVGL cua firmware tu ve).

    <toolkit>/.venv/bin/python -I emu/shots.py <thu muc fit3-toolkit> [thu muc anh ra, mac dinh build/shots]

Can local/re/main-stock.bin trong toolkit (fwx.py trich tu stock-aza3.bin). Khong can phong cua vong: app mang phong rieng.
Gioi han cua emulator (docs/details.md muc 7): khong co man hinh that, cham, thoi gian; cac o bo goc co con thi ve sai. Khong kiem tra duoc viec dien thoai
ghi duoc vao RAM cua vong hay khong: dieu do chi thu duoc tren vong that."""
import os, struct, sys, tempfile, zlib
HERE = os.path.dirname(os.path.abspath(__file__)); ROOT = os.path.dirname(HERE)
REPLAY = sys.argv[sys.argv.index("--replay") + 1] if "--replay" in sys.argv else None     # tep hex: moi dong mot khung lay tu logcat dien thoai
ARGS = [a for a in sys.argv[1:] if a != "--replay" and a != REPLAY]
TK = os.path.abspath(ARGS[0]); OUT = ARGS[1] if len(ARGS) > 1 else os.path.join(ROOT, "build", "shots")
for d in ("src/emu", "src/f3x", "src/watch", "src/assets"): sys.path.insert(0, os.path.join(TK, d))
from screenshot import Screen
from probe_lvgl import A
import f3x

IMG = os.path.join(TK, "local/re/main-stock.bin"); APP = os.path.join(ROOT, "app"); SRC = os.path.join(APP, "navhud.c")
BT_HEAP = 0x2011e2f4; HIDDEN = 1
MSG_NAV, MSG_NAV_CLEAR, MSG_SPEED, MSG_ICON_PART = 0x10, 0x11, 0x12, 0x21

def crc16(b):
    c = 0xffff
    for x in b:
        c ^= x << 8
        for _ in range(8): c = ((c << 1) ^ 0x1021) & 0xffff if c & 0x8000 else (c << 1) & 0xffff
    return c
def msg(seq, typ, payload, bad=False):
    body = bytes([typ]) + struct.pack("<H", len(payload)) + payload; c = crc16(body) ^ (0xffff if bad else 0)
    return b"NHD1" + struct.pack("<H", seq) + body + struct.pack("<H", c)
def tlv(**kw):
    tags = dict(dist=1, road=2, desc=3, ete=4, total=5, eta=6); out = b""
    for k, v in kw.items():
        if k == "icon": out += bytes([7, 4]) + struct.pack("<I", v)
        elif v: b = v.encode("utf-8"); out += bytes([tags[k], len(b)]) + b
    return out
def arrow_bits(kind):
    """anh mui ten 48 x 48, 1 bit/diem, bit cao truoc (giong anh dien thoai gui cho ESP32)"""
    from PIL import Image, ImageDraw
    im = Image.new("1", (48, 48), 0); d = ImageDraw.Draw(im)
    if kind == "left": d.line([(34, 44), (34, 16), (14, 16)], fill=1, width=7); d.polygon([(16, 4), (2, 16), (16, 28)], fill=1)
    elif kind == "right": d.line([(14, 44), (14, 16), (34, 16)], fill=1, width=7); d.polygon([(32, 4), (46, 16), (32, 28)], fill=1)
    else: d.line([(24, 46), (24, 10)], fill=1, width=7); d.polygon([(10, 16), (24, 2), (38, 16)], fill=1)
    px = im.load(); out = bytearray()
    for y in range(48):
        for xb in range(6):
            v = 0
            for i in range(8): v |= (1 if px[xb * 8 + i, y] else 0) << (7 - i)
            out.append(v)
    return bytes(out)
def icon_parts(kind):
    bits = arrow_bits(kind); h = zlib.crc32(bits) & 0xffffffff
    return h, [struct.pack("<IBBBB", h, 48, 48, p, 2) + bits[p * 144:(p + 1) * 144] for p in range(2)]

def main():
    if not os.path.exists(IMG): print("SKIP: can %s" % IMG); return 0
    os.makedirs(OUT, exist_ok=True)
    s = Screen(IMG, os.path.join(TK, "local/assets/fonts")); e = s.e; s.seed_txt()
    calls = []; e.hook(0x2c224f2c, lambda em: calls.append("keep") or 0); e.hook(0x2c1423f8, lambda em: calls.append(("motor", em.arg(0), em.arg(1))) or 1)
    # nap app nhu hub lam: anh dich chuyen den BASE
    image, off, rel = f3x.compile_app(SRC, tempfile.mkdtemp(prefix="navhud_emu_"), [APP]); img = bytearray(image)
    BASE = s.heap; s.heap += (len(img) + 15) & ~15                                   # khoi ma nam trong heap app, nhu hub cap tren vong (vung 0x204xxxxx la heap LVGL cua emulator)
    for o in rel: struct.pack_into("<I", img, o, (struct.unpack_from("<I", img, o)[0] + BASE - f3x.LINK_BASE) & 0xffffffff)
    e.write(BASE, bytes(img)); app = BASE + off; create, back, destroy = e.u32(app + 8), e.u32(app + 12), e.u32(app + 16)
    scr = e.call(A["obj_create"], 0); e.call(0x2c27d53c, scr, 0, 0); e.call(0x2c27d55c, scr, 255, 0)
    state = e.call(create, scr, max_insns=200_000_000); timer = e.u32(state)
    res = []; ok = lambda name, cond, obs="": (res.append(bool(cond)), print("%s %s %s" % ("PASS" if cond else "FAIL", name, obs)))
    ok("create tra ve trang thai va tao timer", state and timer, hex(state))
    kids = [e.u32(e.u32(e.u32(scr + 8)) + 4 * i) for i in range(e.u32(e.u32(scr + 8) + 4))]
    ok("7 widget: canh bao, anh, so, don vi, o chu duoi, 2 dong cho", len(kids) == 7, len(kids))
    warn, pic, dist, unit, road, msg1, msg2 = kids
    text = lambda o: e.cstr(e.u32(o + 0x2c)).encode("latin1").decode("utf-8", "replace"); vis = lambda o: not (e.u32(o + 0x24) & HIDDEN)
    s.show(scr)
    def tick(ms):
        for _ in range(ms // 100): s.tick += 100; e.call(e.u32(timer + 8), timer, max_insns=400_000_000)
    def shot(name): e.call(0x2c2782a8, scr); s.tick += 30; e.call(0x2c28a46c, max_insns=4_000_000_000); s.png(os.path.join(OUT, name + ".png")); print("  anh", name)
    where = [BT_HEAP + 0x40]
    def frame(m, service=25):
        """khung giao thuc phu kien Samsung nhu dien thoai ghi len dong ho (Fit3Proto.frame tren Android)"""
        body = bytes([0, 0, service, service]) + m; c = 0
        for x in body:
            c ^= x
            for _ in range(8): c = (c >> 1) ^ 0xA001 if c & 1 else c >> 1
        return bytes([len(body), len(body)]) + body + bytes([c >> 8, c & 0xff])
    def send(m, at=None):
        f = frame(m); a = at or where[0]; e.write(a, f); where[0] = a + len(f) + 8
    if REPLAY:
        # phat lai dung cac byte dien thoai that tao ra (adb logcat, dong "fit3 frame <hex>"): khong boc them, ghi nguyen khung
        frames = [bytes.fromhex(l.split("fit3 frame", 1)[1].strip()) for l in open(REPLAY) if "fit3 frame" in l]
        for f in frames: a = where[0]; e.write(a, f); where[0] = a + len(f) + 8
        tick(300)
        print("%d khung; so: %r %r | o chu: %r | anh: %s | canh bao: %s" % (len(frames), text(dist), text(unit), text(road), vis(pic), vis(warn)))
        shot("replay"); return 0
    ok("man hinh cho: NavHUD / Chờ điện thoại…", vis(msg1) and vis(msg2) and text(msg1) == "NavHUD" and text(msg2) == "Chờ điện thoại…" and not vis(dist), (text(msg1), text(msg2)))
    shot("01_cho_dien_thoai")
    tick(300); ok("moi nhip goi ham giu man hinh sang", calls.count("keep") >= 3, calls.count("keep"))
    # chi duong: NAV + 2 phan anh, theo thu tu bat ky trong RAM
    h, parts = icon_parts("left"); calls.clear()
    nav450 = msg(2, MSG_NAV, tlv(dist="450 m", road="Đ. Lê Văn Duyệt", desc="về hướng Bến Thành", ete="14 phút", total="4,3 km", eta="11:46", icon=h))
    send(msg(1, MSG_ICON_PART, parts[1])); send(nav450)
    send(msg(3, MSG_ICON_PART, parts[0])); send(msg(4, MSG_SPEED, bytes([42])))
    tick(200)
    ok("so lon 450 va don vi m", vis(dist) and text(dist) == "450" and vis(unit) and text(unit) == "m", (text(dist), text(unit)))
    ok("o chu duoi: ten duong co dau (mo ta, thoi gian, toc do khong hien)", text(road) == "Đ. Lê Văn Duyệt", text(road))
    ok("anh mui ten hien (ca hai phan den, khong theo thu tu)", vis(pic) and not vis(msg1), vis(pic))
    ok("huong re moi: rung mot nhip ngan", calls.count(("motor", 1, 1)) == 1, calls)
    shot("02_chi_duong")
    # cung noi dung gui lai (seq moi): khong rung; ban sao cu (seq da thay) va ban tin hong CRC bi bo qua
    calls.clear(); send(msg(5, MSG_NAV, tlv(dist="450 m", road="Đ. Lê Văn Duyệt", desc="về hướng Bến Thành", ete="14 phút", total="4,3 km", eta="11:46", icon=h)))
    send(nav450); send(msg(6, MSG_NAV, tlv(dist="888 m", icon=h), bad=True)); tick(200)
    ok("gui lai cung noi dung: khong rung; ban sao y het va ban tin sai CRC bi bo qua", not calls.count(("motor", 1, 1)) and text(dist) == "450", (calls, text(dist)))
    # (dien thoai phai giu so thu tu tang dan qua cac lan khoi dong lai: mot ban tin so cu, noi dung khac, chi duoc nhan sau 15 s im lang)
    # doi huong re: anh khac, km
    h2, parts2 = icon_parts("right"); calls.clear()
    for i, p in enumerate(parts2): send(msg(7 + i, MSG_ICON_PART, p))
    send(msg(9, MSG_NAV, tlv(dist="1,2 km", road="Xa lộ Hà Nội", desc="về hướng Thủ Đức", ete="9 phút", total="3,1 km", eta="11:51", icon=h2))); tick(200)
    ok("doi huong: 1,2 km, anh moi, rung lai", text(dist) == "1,2" and text(unit) == "km" and vis(pic) and calls.count(("motor", 1, 1)) == 1, (text(dist), text(unit), calls))
    shot("03_re_phai_km")
    # khoang cach khong phai so, khong ten duong
    send(msg(10, MSG_NAV, tlv(dist="Đang bắt đầu chỉ đường", icon=h2))); tick(200)
    ok("chuoi thay cho khoang cach: so lon an, chu xuong o chu duoi", not vis(dist) and text(road) == "Đang bắt đầu chỉ đường", (vis(dist), text(road)))
    shot("04_bat_dau")
    # ten duong dai: xuong dong trong o 3 dong, thua thi cat o mep
    send(msg(12, MSG_NAV, tlv(dist="80 m", desc="rẽ trái", icon=h))); tick(200); ok("khong co ten duong: o chu duoi hien mo ta", text(road) == "rẽ trái", text(road))
    send(msg(13, MSG_NAV, tlv(dist="80 m", road="Đường Nguyễn Thị Minh Khai nối dài qua cầu Điện Biên Phủ", desc="rẽ trái", icon=h))); tick(200); shot("05_ten_duong_dai")
    # mat lien lac: 31 s khong co ban tin
    tick(31000); ok("31 s im lang (cac ban sao cu van nam trong RAM): canh bao mat lien lac, noi dung giu nguyen", vis(warn) and text(warn) == "Mất liên lạc" and text(dist) == "80", (vis(warn), text(warn), text(dist)))
    shot("06_mat_lien_lac")
    # dien thoai quay lai voi so thu tu bat dau lai tu nho (khoi dong lai app dien thoai)
    calls.clear(); send(msg(0, MSG_NAV, tlv(dist="60 m", road="Đ. Số 2", icon=h))); tick(200)
    ok("sau im lang dai, so thu tu nho hon van duoc nhan (dien thoai khoi dong lai)", text(dist) == "60" and not vis(warn), (text(dist), vis(warn)))
    # het chi duong
    send(msg(1, MSG_NAV_CLEAR, b"")); tick(200)
    ok("het chi duong: man hinh cho 'Đã kết nối / Chưa có chỉ đường'", vis(msg1) and text(msg1) == "Đã kết nối" and text(msg2) == "Chưa có chỉ đường" and not vis(pic) and not vis(dist), (text(msg1), text(msg2)))
    shot("07_da_ket_noi")
    # dong app: timer bi huy, trang thai duoc tra
    freed = []; e.hook(0x2c0eb018, lambda em: freed.append(em.arg(0)) or 0)
    e.call(destroy, state); ok("destroy tra khoi trang thai", state in freed, [hex(x) for x in freed])
    ok("back tra 0 (host dong app)", e.call(back, state) == 0)
    print("%d/%d passed; anh trong %s" % (sum(res), len(res), OUT)); return 0 if all(res) else 1
sys.exit(main())
