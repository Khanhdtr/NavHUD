import cadquery as cq

# ==============================================================================
# 1. THAM SỐ THIẾT KẾ CHÍNH (ĐƠN VỊ: MM)
# ==============================================================================
BOX_L = 104.0
BOX_W = 68.0
BOTTOM_H = 22.0        # Tăng nhẹ 1mm để tạo khoảng sáng an toàn giữa ESP32 và OLED
TOP_H = 9.0            # Tổng chiều cao = 31.0 mm
WALL_T = 2.4
BOTTOM_T = 2.8
TOP_T = 2.6
CORNER_R = 5.0
CLEARANCE = 0.25

# Gờ chống nước bắn nhẹ Labyrinth
LAB_H = 2.4
LAB_W = 1.1

# 4 Bu lông M3 & Đai ốc lục giác M3 ở 4 góc
M3_INSET = 6.2
M3_HOLE_D = 3.3
M3_HEAD_D = 5.8
M3_HEAD_H = 3.2
M3_NUT_AF = 5.75
M3_NUT_H = 3.0

# Màn hình OLED 1.3" (35.40 x 33.50 mm, vùng hiển thị 29.42 x 14.70 mm)
OLED_CX = 31.5
OLED_CY = 34.0
OLED_PCB_L = 35.4
OLED_PCB_W = 33.5
OLED_PCB_T = 1.2
OLED_WIN_L = 30.0
OLED_WIN_W = 15.3
OLED_WIN_OFFSET_Y = -1.05
OLED_HOLE_DX = 30.4
OLED_HOLE_DY = 28.5
OLED_RECESS_D = 1.2

# Khung giữ OLED độc lập (OLED_Frame)
FRAME_T = 2.2
FRAME_PIN_D = 2.3

# Nút nhấn kim loại 12mm (bên phải màn hình)
BTN_CX = 83.5
BTN_CY = 34.0
BTN_HOLE_D = 12.3

# Khoang Pin LiPo 3.7V (48 x 37 x 12 mm + đệm EVA 1.5mm)
BAT_L = 49.5
BAT_W = 38.5
BAT_WALL_H = 13.5
BAT_CX = 74.0
BAT_CY = 44.5

# Mạch sạc TP4056 USB-C (32 x 20 x 6 mm) - Cạnh bên trái
CHG_L = 32.2
CHG_W = 20.2
CHG_STANDOFF_H = 4.0
CHG_CX = WALL_T + CHG_L / 2.0 + 0.3
CHG_CY = 19.5
USBC_W = 9.4
USBC_H = 3.6
USBC_Z = BOTTOM_T + CHG_STANDOFF_H + 2.2

# Board ESP32-WROOM-32S (51.95 x 28.20 mm, lỗ tâm 42.0 x 23.0 mm)
ESP_CX = 48.0
ESP_CY = 18.0
ESP_HOLE_DX = 42.0
ESP_HOLE_DY = 23.0
ESP_STANDOFF_H = 4.5
ESP_BOSS_D = 5.6
ESP_PILOT_D = 2.2

m3_pts = [
    (M3_INSET, M3_INSET),
    (BOX_L - M3_INSET, M3_INSET),
    (M3_INSET, BOX_W - M3_INSET),
    (BOX_L - M3_INSET, BOX_W - M3_INSET),
]


def base_rounded_rect(length, width, height, radius):
    return (
        cq.Workplane("XY")
        .rect(length, width, centered=False)
        .extrude(height)
        .edges("|Z")
        .fillet(radius)
    )


def build_bottom():
    body = base_rounded_rect(BOX_L, BOX_W, BOTTOM_H, CORNER_R)

    inner_l = BOX_L - 2 * WALL_T
    inner_w = BOX_W - 2 * WALL_T
    inner_r = max(1.0, CORNER_R - WALL_T)
    cavity = (
        cq.Workplane("XY")
        .workplane(offset=BOTTOM_T)
        .center(WALL_T, WALL_T)
        .rect(inner_l, inner_w, centered=False)
        .extrude(BOTTOM_H - BOTTOM_T + 1.0)
        .edges("|Z")
        .fillet(inner_r)
    )
    body = body.cut(cavity)

    # Bậc gờ Labyrinth dương phía trong mép trên thân dưới
    step_cut_outer = (
        cq.Workplane("XY")
        .workplane(offset=BOTTOM_H - LAB_H)
        .rect(BOX_L + 2.0, BOX_W + 2.0, centered=False)
        .translate((-1.0, -1.0, 0))
        .extrude(LAB_H + 0.5)
    )
    step_keep_inner = (
        cq.Workplane("XY")
        .workplane(offset=BOTTOM_H - LAB_H)
        .center(LAB_W, LAB_W)
        .rect(BOX_L - 2 * LAB_W, BOX_W - 2 * LAB_W, centered=False)
        .extrude(LAB_H + 0.5)
        .edges("|Z")
        .fillet(max(1.0, CORNER_R - LAB_W))
    )
    body = body.cut(step_cut_outer.cut(step_keep_inner))

    # 4 trụ góc M3 + hốc lục giác đai ốc ở mặt đáy
    for x, y in m3_pts:
        boss = (
            cq.Workplane("XY")
            .workplane(offset=BOTTOM_T - 0.1)
            .center(x, y)
            .circle(4.8)
            .extrude(BOTTOM_H - BOTTOM_T - LAB_H + 0.1)
        )
        hole = (
            cq.Workplane("XY")
            .workplane(offset=-0.5)
            .center(x, y)
            .circle(M3_HOLE_D / 2.0)
            .extrude(BOTTOM_H + 1.0)
        )
        nut_pocket = (
            cq.Workplane("XY")
            .workplane(offset=-0.1)
            .center(x, y)
            .polygon(6, M3_NUT_AF / 0.8660254)
            .extrude(M3_NUT_H + 0.1)
        )
        body = body.union(boss).cut(hole).cut(nut_pocket)

    # Khoang chứa Pin LiPo 3.7V + rãnh thoát dây
    bat_outer = (
        cq.Workplane("XY")
        .workplane(offset=BOTTOM_T - 0.1)
        .center(BAT_CX, BAT_CY)
        .rect(BAT_L + 2.4, BAT_W + 2.4)
        .extrude(BAT_WALL_H + 0.1)
    )
    bat_inner = (
        cq.Workplane("XY")
        .workplane(offset=BOTTOM_T)
        .center(BAT_CX, BAT_CY)
        .rect(BAT_L, BAT_W)
        .extrude(BAT_WALL_H + 1.0)
    )
    bat_wire_slot = (
        cq.Workplane("XY")
        .workplane(offset=BOTTOM_T + 5.0)
        .center(BAT_CX - BAT_L / 2.0 - 1.2, BAT_CY - 8.0)
        .rect(3.0, 6.0)
        .extrude(BAT_WALL_H)
    )
    body = body.union(bat_outer).cut(bat_inner).cut(bat_wire_slot)

    # 4 trụ đỡ board ESP32-WROOM-32S
    esp_pts = [
        (ESP_CX - ESP_HOLE_DX / 2.0, ESP_CY - ESP_HOLE_DY / 2.0),
        (ESP_CX + ESP_HOLE_DX / 2.0, ESP_CY - ESP_HOLE_DY / 2.0),
        (ESP_CX - ESP_HOLE_DX / 2.0, ESP_CY + ESP_HOLE_DY / 2.0),
        (ESP_CX + ESP_HOLE_DX / 2.0, ESP_CY + ESP_HOLE_DY / 2.0),
    ]
    for x, y in esp_pts:
        standoff = (
            cq.Workplane("XY")
            .workplane(offset=BOTTOM_T - 0.1)
            .center(x, y)
            .circle(ESP_BOSS_D / 2.0)
            .extrude(ESP_STANDOFF_H + 0.1)
        )
        pilot = (
            cq.Workplane("XY")
            .workplane(offset=BOTTOM_T + 0.5)
            .center(x, y)
            .circle(ESP_PILOT_D / 2.0)
            .extrude(ESP_STANDOFF_H + 0.5)
        )
        body = body.union(standoff).cut(pilot)

    # Giá giữ mạch sạc TP4056 + gờ chặn dọc/ngang
    chg_pad = (
        cq.Workplane("XY")
        .workplane(offset=BOTTOM_T - 0.1)
        .center(CHG_CX, CHG_CY)
        .rect(CHG_L, CHG_W)
        .extrude(CHG_STANDOFF_H + 0.1)
    )
    chg_backstop = (
        cq.Workplane("XY")
        .workplane(offset=BOTTOM_T + CHG_STANDOFF_H - 0.1)
        .center(CHG_CX + CHG_L / 2.0 + 0.8, CHG_CY)
        .rect(1.6, CHG_W)
        .extrude(2.2)
    )
    chg_rail_low = (
        cq.Workplane("XY")
        .workplane(offset=BOTTOM_T + CHG_STANDOFF_H - 0.1)
        .center(CHG_CX, CHG_CY - CHG_W / 2.0 - 0.7)
        .rect(CHG_L, 1.4)
        .extrude(2.2)
    )
    chg_rail_high = (
        cq.Workplane("XY")
        .workplane(offset=BOTTOM_T + CHG_STANDOFF_H - 0.1)
        .center(CHG_CX, CHG_CY + CHG_W / 2.0 + 0.7)
        .rect(CHG_L, 1.4)
        .extrude(2.2)
    )
    body = body.union(chg_pad).union(chg_backstop).union(chg_rail_low).union(chg_rail_high)

    # Lỗ cổng USB-C + hốc lõm che nước bắn nhẹ trên thành trái
    usbc_hole = (
        cq.Workplane("YZ")
        .workplane(offset=-0.5)
        .center(CHG_CY, USBC_Z)
        .slot2D(USBC_W, USBC_H)
        .extrude(WALL_T + 2.0)
    )
    usbc_hood_recess = (
        cq.Workplane("YZ")
        .workplane(offset=-0.1)
        .center(CHG_CY, USBC_Z)
        .slot2D(USBC_W + 3.6, USBC_H + 2.6)
        .extrude(1.1)
    )
    body = body.cut(usbc_hole).cut(usbc_hood_recess)

    # Điểm buộc dây rút chống rung dây điện (cắt khe luồn dây chuẩn theo Y)
    tie_post = (
        cq.Workplane("XY")
        .workplane(offset=BOTTOM_T - 0.1)
        .center(45.0, 44.0)
        .rect(6.0, 6.0)
        .extrude(5.0)
    )
    tie_slot = (
        cq.Workplane("XY")
        .workplane(offset=BOTTOM_T + 1.8)
        .center(45.0, 44.0)
        .rect(7.0, 2.0)
        .extrude(2.0)
    )
    body = body.union(tie_post).cut(tie_slot)

    return body.edges("<Z").fillet(1.2)


def build_top():
    lid = base_rounded_rect(BOX_L, BOX_W, TOP_H, CORNER_R)

    inner_l = BOX_L - 2 * WALL_T
    inner_w = BOX_W - 2 * WALL_T
    cavity = (
        cq.Workplane("XY")
        .workplane(offset=-0.5)
        .center(WALL_T, WALL_T)
        .rect(inner_l, inner_w, centered=False)
        .extrude(TOP_H - TOP_T + 0.5)
        .edges("|Z")
        .fillet(max(1.0, CORNER_R - WALL_T))
    )
    lid = lid.cut(cavity)

    # Rãnh Labyrinth âm ăn khớp thân dưới
    groove_outer = (
        cq.Workplane("XY")
        .workplane(offset=-0.1)
        .center(LAB_W - CLEARANCE, LAB_W - CLEARANCE)
        .rect(
            BOX_L - 2 * (LAB_W - CLEARANCE),
            BOX_W - 2 * (LAB_W - CLEARANCE),
            centered=False,
        )
        .extrude(LAB_H + CLEARANCE + 0.1)
        .edges("|Z")
        .fillet(max(1.0, CORNER_R - LAB_W + CLEARANCE))
    )
    groove_inner = (
        cq.Workplane("XY")
        .workplane(offset=-0.2)
        .center(WALL_T, WALL_T)
        .rect(inner_l, inner_w, centered=False)
        .extrude(LAB_H + CLEARANCE + 0.3)
        .edges("|Z")
        .fillet(max(1.0, CORNER_R - WALL_T))
    )
    lid = lid.cut(groove_outer.cut(groove_inner))

    # 4 trụ góc trên nắp + lỗ bậc giấu đầu bu lông M3
    for x, y in m3_pts:
        boss = (
            cq.Workplane("XY")
            .workplane(offset=LAB_H + CLEARANCE)
            .center(x, y)
            .circle(4.8)
            .extrude(TOP_H - LAB_H - CLEARANCE - 0.1)
        )
        through_hole = (
            cq.Workplane("XY")
            .workplane(offset=-0.5)
            .center(x, y)
            .circle(M3_HOLE_D / 2.0)
            .extrude(TOP_H + 1.0)
        )
        cbore = (
            cq.Workplane("XY")
            .workplane(offset=TOP_H - M3_HEAD_H)
            .center(x, y)
            .circle(M3_HEAD_D / 2.0)
            .extrude(M3_HEAD_H + 0.5)
        )
        lid = lid.union(boss).cut(through_hole).cut(cbore)

    # Cửa sổ OLED 1.3" + vát lõm bảo vệ + hốc định vị PCB
    oled_win = (
        cq.Workplane("XY")
        .workplane(offset=-0.5)
        .center(OLED_CX, OLED_CY + OLED_WIN_OFFSET_Y)
        .rect(OLED_WIN_L, OLED_WIN_W)
        .extrude(TOP_H + 1.0)
    )
    oled_bevel = (
        cq.Workplane("XY")
        .workplane(offset=TOP_H - OLED_RECESS_D)
        .center(OLED_CX, OLED_CY + OLED_WIN_OFFSET_Y)
        .rect(OLED_WIN_L + 2.4, OLED_WIN_W + 2.4)
        .extrude(OLED_RECESS_D + 0.5)
    )
    oled_pocket = (
        cq.Workplane("XY")
        .workplane(offset=TOP_H - TOP_T - 0.8)
        .center(OLED_CX, OLED_CY)
        .rect(OLED_PCB_L + 0.4, OLED_PCB_W + 0.4)
        .extrude(0.9)
    )
    lid = lid.cut(oled_win).cut(oled_bevel).cut(oled_pocket)

    # 4 chốt giữ khung OLED độc lập
    oled_corners = [
        (OLED_CX - OLED_HOLE_DX / 2.0, OLED_CY - OLED_HOLE_DY / 2.0),
        (OLED_CX + OLED_HOLE_DX / 2.0, OLED_CY - OLED_HOLE_DY / 2.0),
        (OLED_CX - OLED_HOLE_DX / 2.0, OLED_CY + OLED_HOLE_DY / 2.0),
        (OLED_CX + OLED_HOLE_DX / 2.0, OLED_CY + OLED_HOLE_DY / 2.0),
    ]
    for x, y in oled_corners:
        post = (
            cq.Workplane("XY")
            .workplane(offset=TOP_H - TOP_T - 3.6)
            .center(x, y)
            .circle(2.2)
            .extrude(3.7)
        )
        pin_hole = (
            cq.Workplane("XY")
            .workplane(offset=TOP_H - TOP_T - 3.8)
            .center(x, y)
            .circle(1.0)
            .extrude(3.0)
        )
        lid = lid.union(post).cut(pin_hole)

    # Lỗ lắp nút nhấn kim loại 12mm bên phải màn hình
    btn_hole = (
        cq.Workplane("XY")
        .workplane(offset=-0.5)
        .center(BTN_CX, BTN_CY)
        .circle(BTN_HOLE_D / 2.0)
        .extrude(TOP_H + 1.0)
    )
    lid = lid.cut(btn_hole)

    # Chỉ bo viền ngoài mặt nắp (không bo viền cửa sổ, lỗ nút, lỗ bu lông)
    return lid.faces(">Z").wires(cq.selectors.LengthNthSelector(-1)).edges().fillet(1.2)


def build_oled_frame():
    frame_l = OLED_PCB_L + 3.6
    frame_w = OLED_PCB_W + 3.6
    frame = (
        cq.Workplane("XY")
        .rect(frame_l, frame_w)
        .extrude(FRAME_T)
        .edges("|Z")
        .fillet(2.0)
    )
    cutout = (
        cq.Workplane("XY")
        .workplane(offset=-0.5)
        .rect(OLED_PCB_L - 6.5, OLED_PCB_W - 6.5)
        .extrude(FRAME_T + 1.0)
    )
    frame = frame.cut(cutout)

    for dx in (-OLED_HOLE_DX / 2.0, OLED_HOLE_DX / 2.0):
        for dy in (-OLED_HOLE_DY / 2.0, OLED_HOLE_DY / 2.0):
            h = (
                cq.Workplane("XY")
                .workplane(offset=-0.5)
                .center(dx, dy)
                .circle(FRAME_PIN_D / 2.0)
                .extrude(FRAME_T + 1.0)
            )
            frame = frame.cut(h)

    return frame


if __name__ == "__main__":
    bottom_part = build_bottom()
    top_part = build_top()
    oled_frame_part = build_oled_frame()

    cq.exporters.export(bottom_part, "Enclosure_Bottom.stl")
    cq.exporters.export(top_part, "Enclosure_Top.stl")
    cq.exporters.export(oled_frame_part, "OLED_Frame.stl")

    assy = cq.Assembly(name="ESP32_OLED_Car_Enclosure")
    assy.add(bottom_part, name="Enclosure_Bottom", color=cq.Color(0.18, 0.20, 0.22, 1.0))
    assy.add(
        oled_frame_part,
        name="OLED_Frame",
        loc=cq.Location(cq.Vector(OLED_CX, OLED_CY, BOTTOM_H + TOP_H - TOP_T - OLED_PCB_T - FRAME_T)),
        color=cq.Color(0.25, 0.27, 0.30, 1.0),
    )
    assy.add(
        top_part,
        name="Enclosure_Top",
        loc=cq.Location(cq.Vector(0, 0, BOTTOM_H)),
        color=cq.Color(0.18, 0.20, 0.22, 1.0),
    )
    assy.save("Full_Assembly.step")
    print("Đã xuất: Enclosure_Bottom.stl, Enclosure_Top.stl, OLED_Frame.stl, Full_Assembly.step")