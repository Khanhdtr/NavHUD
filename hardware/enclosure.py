"""Hộp NavHUD, bố trí xếp chồng: pin dưới, ESP32 giữa, OLED trên; nút và mạch sạc ở cột bên phải.

Đơn vị mm. Gốc toạ độ ở góc trái, phía dưới, mặt đáy hộp. X: chiều dài, Y: chiều rộng, Z: chiều cao.
Chạy: python enclosure.py  (file xuất ra nằm trong thư mục output/)
"""
import os

import cadquery as cq

# ---------------- LINH KIỆN (số đo từ thư mục module/) ----------------
BAT_L, BAT_W, BAT_T = 45.0, 34.0, 10.0          # pin LiPo 103443
ESP_L, ESP_W, ESP_PCB_T = 51.95, 28.2, 1.6
ESP_HOLE_DX, ESP_HOLE_DY = 42.0, 23.0
ESP_PIN_DOWN = 8.5      # GIẢ ĐỊNH: header 2.54 hàn sẵn, chân chĩa xuống; dây hàn thẳng, không dùng đầu Dupont
ESP_TOP_H = 3.1         # GIẢ ĐỊNH: chiều cao module WROOM trên mặt board
OLED_L, OLED_W, OLED_PCB_T = 35.4, 33.5, 1.2
OLED_GLASS_T = 1.5                               # 2.7 - 1.2 trên bản vẽ
OLED_HOLE_DX, OLED_HOLE_DY = 30.4, 28.5
OLED_VIEW_L, OLED_VIEW_W = 30.0, 15.3            # cửa sổ (vùng hiển thị 29.42 x 14.70)
OLED_VIEW_DY = 2.05                              # tâm vùng hiển thị lệch về phía chân cắm
CHG_L, CHG_W, CHG_PCB_T = 26.0, 17.0, 1.2       # TP4056 USB-C
BTN_HOLE_D = 12.3
BTN_DEPTH = 20.0        # GIẢ ĐỊNH: phần nút nằm dưới vành, kể cả chân hàn

# ---------------- VỎ HỘP ----------------
BOX_L, BOX_W = 83.0, 58.0
WALL_T, BOTTOM_T, TOP_T, TOP_H = 2.4, 2.8, 2.6, 9.0
CORNER_R = 5.0
CLEARANCE = 0.25
LAB_H, LAB_W = 2.4, 1.1                          # gờ chồng mí
M3_INSET, M3_HOLE_D, M3_HEAD_D, M3_HEAD_H = 6.2, 3.3, 6.2, 3.2
M3_NUT_AF, M3_NUT_H = 5.75, 3.0
M2_PILOT_D = 1.7        # lỗ mồi cho vít M2 tự ren

# ---------------- BỐ TRÍ ----------------
MID_Y = BOX_W / 2.0
BAT_X0 = 6.0                                     # mép trong bên trái của khoang pin
BAT_IN_L, BAT_IN_W = BAT_L + 1.5, BAT_W + 1.5
BAT_WALL = 1.2
BAT_WALL_H = BAT_T + 1.5                         # 1.5 cho đệm EVA
TRAY_Z = BOTTOM_T + BAT_WALL_H                   # khay ESP32 đặt trên thành khoang pin
TRAY_T = 1.6
ESP_X0 = 3.0
ESP_CX = ESP_X0 + ESP_L / 2.0
ESP_Z = 22.3                                     # mặt dưới board ESP32
OLED_CX, OLED_CY = 28.0, MID_Y + 1.0             # lệch 1 mm để chân cắm OLED lọt ra ngoài mép ESP32
OLED_Z = 28.6                                    # mặt sau board OLED
CEIL_Z = OLED_Z + OLED_PCB_T + OLED_GLASS_T      # mặt trong của nắp (kính tì vào đây)
TOTAL_H = CEIL_Z + TOP_T
BOTTOM_H = TOTAL_H - TOP_H
FRAME_T = 1.5
BTN_CX, BTN_CY = 68.0, MID_Y
CHG_X0 = BOX_L - WALL_T - 0.2 - CHG_L            # mép trái board sạc, USB-C quay ra thành phải
CHG_CY = MID_Y
CHG_Z = BOTTOM_T + 2.0                           # mặt dưới board sạc
USBC_W, USBC_H = 9.4, 3.6
USBC_Z = CHG_Z + CHG_PCB_T + 1.6

# lỗ cổng micro USB của ESP32 trên thành trái (đủ rộng để lọt cả vỏ nhựa đầu cáp)
ESP_USB_W, ESP_USB_H = 12.0, 8.0
ESP_USB_Z = ESP_Z + ESP_PCB_T + 1.35             # tâm cổng, cổng cao 2.7

M3_PTS = [(x, y) for x in (M3_INSET, BOX_L - M3_INSET) for y in (M3_INSET, BOX_W - M3_INSET)]
ESP_PTS = [(ESP_CX + sx * ESP_HOLE_DX / 2.0, MID_Y + sy * ESP_HOLE_DY / 2.0) for sx in (-1, 1) for sy in (-1, 1)]
OLED_PTS = [(OLED_CX + sx * OLED_HOLE_DX / 2.0, OLED_CY + sy * OLED_HOLE_DY / 2.0) for sx in (-1, 1) for sy in (-1, 1)]


def box(x0, x1, y0, y1, z0, z1):
    return cq.Workplane("XY").box(x1 - x0, y1 - y0, z1 - z0, centered=False).translate((x0, y0, z0))


def cyl(x, y, z0, z1, d):
    return cq.Workplane("XY").workplane(offset=z0).center(x, y).circle(d / 2.0).extrude(z1 - z0)


def rounded(x0, x1, y0, y1, z0, z1, r):
    return box(x0, x1, y0, y1, z0, z1).edges("|Z").fillet(r)


def esp_usb_hole():
    """Lỗ nằm vắt qua mí ghép nên phải cắt cả thân dưới lẫn nắp."""
    y0, y1 = MID_Y - ESP_USB_W / 2.0, MID_Y + ESP_USB_W / 2.0
    z0, z1 = ESP_USB_Z - ESP_USB_H / 2.0, ESP_USB_Z + ESP_USB_H / 2.0
    return box(-1, WALL_T + 0.1, y0, y1, z0, z1).edges("|X").fillet(2.0)


def build_bottom():
    body = rounded(0, BOX_L, 0, BOX_W, 0, BOTTOM_H, CORNER_R)
    body = body.faces("<Z").edges().fillet(1.2)
    body = body.cut(rounded(WALL_T, BOX_L - WALL_T, WALL_T, BOX_W - WALL_T,
                            BOTTOM_T, BOTTOM_H + 1, CORNER_R - WALL_T))
    ring = box(-1, BOX_L + 1, -1, BOX_W + 1, BOTTOM_H - LAB_H, BOTTOM_H + 0.5).cut(
        rounded(LAB_W, BOX_L - LAB_W, LAB_W, BOX_W - LAB_W,
                BOTTOM_H - LAB_H, BOTTOM_H + 0.5, CORNER_R - LAB_W))
    body = body.cut(ring)

    # khoang pin + khe luồn dây sang mạch sạc
    bx0, bx1 = BAT_X0, BAT_X0 + BAT_IN_L
    by0, by1 = MID_Y - BAT_IN_W / 2.0, MID_Y + BAT_IN_W / 2.0
    body = body.union(box(bx0 - BAT_WALL, bx1 + BAT_WALL, by0 - BAT_WALL, by1 + BAT_WALL,
                          BOTTOM_T - 0.1, TRAY_Z))
    body = body.cut(box(bx0, bx1, by0, by1, BOTTOM_T, TRAY_Z + 1))

    # trụ bu lông M3 ở góc + hốc đai ốc
    for x, y in M3_PTS:
        body = body.union(cyl(x, y, BOTTOM_T - 0.1, BOTTOM_H - LAB_H, 9.6))
    body = body.cut(box(bx0, bx1, by0, by1, BOTTOM_T, TRAY_Z + 1))
    for x, y in M3_PTS:
        body = body.cut(cyl(x, y, -0.5, BOTTOM_H + 1, M3_HOLE_D))
        nut = cq.Workplane("XY").workplane(offset=-0.1).center(x, y).polygon(6, M3_NUT_AF / 0.8660254).extrude(M3_NUT_H + 0.1)
        body = body.cut(nut)

    # đệm và gờ giữ mạch sạc
    cx1 = CHG_X0 + CHG_L
    y0, y1 = CHG_CY - CHG_W / 2.0, CHG_CY + CHG_W / 2.0
    body = body.union(box(CHG_X0, cx1, y0 + 2, y1 - 2, BOTTOM_T - 0.1, CHG_Z))
    body = body.union(box(CHG_X0 - 1.6, CHG_X0, y0, y1, BOTTOM_T - 0.1, CHG_Z + 2.2))
    body = body.union(box(CHG_X0, cx1, y0 - 1.6, y0 - 0.2, BOTTOM_T - 0.1, CHG_Z + 2.2))
    body = body.union(box(CHG_X0, cx1, y1 + 0.2, y1 + 1.6, BOTTOM_T - 0.1, CHG_Z + 2.2))
    body = body.cut(box(bx0 + BAT_IN_L - 1, bx0 + BAT_IN_L + BAT_WALL + 0.5,
                        MID_Y - 16, MID_Y - 11, TRAY_Z - 5, TRAY_Z + 1))

    # lỗ USB-C và hốc cho đầu cắm trên thành phải
    hole = cq.Workplane("YZ").workplane(offset=BOX_L - WALL_T - 0.5).center(CHG_CY, USBC_Z).slot2D(USBC_W + 0.2, USBC_H + 0.2).extrude(WALL_T + 1.0)
    hood = cq.Workplane("YZ").workplane(offset=BOX_L - 1.1).center(CHG_CY, USBC_Z).slot2D(USBC_W + 3.6, USBC_H + 3.0).extrude(1.6)
    return body.cut(hole).cut(hood).cut(esp_usb_hole())


def build_top():
    """Nắp, dựng theo toạ độ lắp ráp (đáy nắp ở Z = BOTTOM_H)."""
    lid = rounded(0, BOX_L, 0, BOX_W, BOTTOM_H, TOTAL_H, CORNER_R)
    lid = lid.faces(">Z").edges().fillet(1.2)
    lid = lid.cut(rounded(WALL_T, BOX_L - WALL_T, WALL_T, BOX_W - WALL_T,
                          BOTTOM_H - 1, CEIL_Z, CORNER_R - WALL_T))
    # trụ bu lông: tì xuống đúng trụ của thân dưới
    for x, y in M3_PTS:
        lid = lid.union(cyl(x, y, BOTTOM_H - LAB_H, CEIL_Z + 0.1, 9.6))
        lid = lid.cut(cyl(x, y, BOTTOM_H - LAB_H - 1, TOTAL_H + 1, M3_HOLE_D))
        lid = lid.cut(cyl(x, y, TOTAL_H - M3_HEAD_H, TOTAL_H + 1, M3_HEAD_D))

    g = LAB_W - CLEARANCE
    groove = rounded(g, BOX_L - g, g, BOX_W - g, BOTTOM_H - LAB_H - 0.1, BOTTOM_H + LAB_H + CLEARANCE, CORNER_R - g).cut(
        rounded(WALL_T, BOX_L - WALL_T, WALL_T, BOX_W - WALL_T,
                BOTTOM_H - LAB_H - 0.2, BOTTOM_H + LAB_H + CLEARANCE + 0.1, CORNER_R - WALL_T))
    lid = lid.cut(groove)

    # 4 trụ OLED: cao bằng độ dày kính, bắt vít M2 xuyên khung và board
    for x, y in OLED_PTS:
        lid = lid.union(cyl(x, y, CEIL_Z - OLED_GLASS_T, CEIL_Z + 0.1, 4.4))
        lid = lid.cut(cyl(x, y, CEIL_Z - OLED_GLASS_T - 0.1, CEIL_Z + 2.0, M2_PILOT_D))

    wy = OLED_CY + OLED_VIEW_DY
    window = box(OLED_CX - OLED_VIEW_L / 2, OLED_CX + OLED_VIEW_L / 2,
                 wy - OLED_VIEW_W / 2, wy + OLED_VIEW_W / 2, CEIL_Z - 1, TOTAL_H + 1)
    recess = box(OLED_CX - OLED_VIEW_L / 2 - 1.2, OLED_CX + OLED_VIEW_L / 2 + 1.2,
                 wy - OLED_VIEW_W / 2 - 1.2, wy + OLED_VIEW_W / 2 + 1.2, TOTAL_H - 1.2, TOTAL_H + 1)
    return lid.cut(esp_usb_hole()).cut(window).cut(recess).cut(cyl(BTN_CX, BTN_CY, CEIL_Z - 1, TOTAL_H + 1, BTN_HOLE_D))


def build_oled_frame():
    """Khung ép mặt sau board OLED, có rãnh hở cho hàng chân cắm."""
    z0, z1 = OLED_Z - FRAME_T, OLED_Z
    f = rounded(OLED_CX - OLED_L / 2, OLED_CX + OLED_L / 2, OLED_CY - OLED_W / 2, OLED_CY + OLED_W / 2, z0, z1, 2.0)
    f = f.cut(box(OLED_CX - 12.5, OLED_CX + 12.5, OLED_CY - 11.5, OLED_CY + 11.5, z0 - 1, z1 + 1))
    f = f.cut(box(OLED_CX - 6.5, OLED_CX + 6.5, OLED_CY + 11.0, OLED_CY + OLED_W, z0 - 1, z1 + 1))
    for x, y in OLED_PTS:
        f = f.cut(cyl(x, y, z0 - 1, z1 + 1, 2.3))
    return f


def build_esp_tray():
    """Khay đỡ ESP32: tấm hẹp nằm giữa hai hàng chân, đặt trên thành khoang pin."""
    x0, x1 = BAT_X0 - BAT_WALL, BAT_X0 + BAT_IN_L + BAT_WALL
    t = box(x0, x1, MID_Y - 10.5, MID_Y + 10.5, TRAY_Z, TRAY_Z + TRAY_T)
    for x, y in ESP_PTS:
        t = t.union(box(x - 2.5, x + 2.5, min(y, MID_Y), max(y, MID_Y), TRAY_Z, TRAY_Z + TRAY_T))
        t = t.union(cyl(x, y, TRAY_Z, ESP_Z, 5.0))
        t = t.cut(cyl(x, y, TRAY_Z + 0.6, ESP_Z + 1, M2_PILOT_D))
    for sy in (-1, 1):
        t = t.cut(box(ESP_CX - 19.2, ESP_CX + 19.2, MID_Y + sy * 12.7 - 1.4, MID_Y + sy * 12.7 + 1.4,
                      TRAY_Z - 1, ESP_Z + 1))
    # 2 gờ chui vào khoang pin để khay không trượt theo chiều dài
    for gx in (BAT_X0 + 0.15, BAT_X0 + BAT_IN_L - 1.35):
        t = t.union(box(gx, gx + 1.2, MID_Y - 8, MID_Y + 8, TRAY_Z - 1.5, TRAY_Z + 0.1))
    return t


if __name__ == "__main__":
    out = os.path.join(os.path.dirname(os.path.abspath(__file__)), "output")
    os.makedirs(out, exist_ok=True)
    bottom, lid, frame, tray = build_bottom(), build_top(), build_oled_frame(), build_esp_tray()
    for name, part in (("Enclosure_Bottom", bottom), ("Enclosure_Top", lid), ("OLED_Frame", frame), ("ESP_Tray", tray)):
        cq.exporters.export(part, os.path.join(out, name + ".stl"))

    assy = cq.Assembly(name="NavHUD_Enclosure")
    dark, grey = cq.Color(0.18, 0.20, 0.22, 1.0), cq.Color(0.45, 0.47, 0.50, 1.0)
    assy.add(bottom, name="Enclosure_Bottom", color=dark)
    assy.add(tray, name="ESP_Tray", color=grey)
    assy.add(frame, name="OLED_Frame", color=grey)
    assy.add(lid, name="Enclosure_Top", color=dark)
    assy.export(os.path.join(out, "Full_Assembly.step"))
    print(f"Đã xuất 4 file STL và Full_Assembly.step. Kích thước hộp: {BOX_L} x {BOX_W} x {TOTAL_H:.1f} mm")
