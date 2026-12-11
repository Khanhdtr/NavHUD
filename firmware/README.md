# NavHUD firmware

Firmware cho màn hình chỉ đường: chip nRF51822 nhận dữ liệu Google Maps từ app Android qua Bluetooth LE
và hiện lên OLED 128x64. Viết bằng C thuần trên nRF5 SDK 12.3 + SoftDevice S130 v2.0.1.

## Tình trạng

| Giai đoạn | Nội dung | Trên bộ giả lập | Trên mạch thật |
|---|---|---|---|
| 1 | Kết nối, điện thoại gửi dữ liệu lên chip | đạt | chờ mạch |
| 2 | Chip gửi ngược lại, app hiện trong khung log tạm | đạt | chờ mạch |
| 3 | OLED: mẫu thử, font tiếng Việt, tốc độ vẽ, chống lưu ảnh | đạt | chờ mạch |
| 4 | Bắt tay app + chip + OLED, hiện đúng dữ liệu như banner trong app | đạt, đã chạy với điện thoại và Google Maps thật | chờ mạch |
| 5 | Kiểm thử, chạy lâu | đạt | chờ mạch |

Phần lõi (giao thức, dữ liệu, vẽ màn hình, điều khiển OLED) là cùng một mã nguồn cho cả bộ giả lập và chip,
nên đã được kiểm thử thật. Phần riêng của chip (`port/nrf51/main.c`: Bluetooth, I2C, watchdog) mới chỉ
biên dịch được, chưa chạy trên mạch.

## Thư mục

    core/           phần lõi, không phụ thuộc phần cứng
      hud_proto     đóng gói bản tin qua các gói 20 byte, CRC, phát hiện mất gói
      hud_model     trạng thái chỉ đường, bộ đệm 4 ảnh mũi tên
      hud_oled      điều khiển SSD1306 / SH1106, chỉ gửi phần màn hình thay đổi
      hud_ui        bố cục màn hình (dùng u8g2 để vẽ vào bộ đệm)
      hud_app       máy trạng thái chính
      hud_fonts.c   font tiếng Việt, tạo bằng fonts/gen_fonts.sh
    port/nrf51/     phần riêng cho chip: main.c, board_config.h, Makefile, bản đồ bộ nhớ
    port/host/      hudsim: chạy phần lõi trên máy tính, có OLED và đồng hồ ảo
    sim/            công cụ Python: giao thức, kịch bản kiểm thử, cầu nối với điện thoại
    tests/          kiểm thử đơn vị cho giao thức
    tools_py/       gộp tệp nạp, báo cáo bộ nhớ, đọc thông tin chip

Công cụ nằm ở `../tools`: bộ biên dịch ARM GCC 12.3.1, nRF5 SDK 12.3, u8g2, pyOCD (trong `venv`).

## Chạy thử không cần phần cứng

    make test        # 536 phép kiểm tra giao thức, có dò lỗi bộ nhớ
    make simtest     # 18 kịch bản trên bộ giả lập, gồm chạy 24 giờ ảo và phát lại nhật ký Maps thật
    make screens     # xuất ảnh các màn hình ra build/screens/

Nối điện thoại thật với bộ giả lập qua cáp USB:

    adb reverse tcp:47800 tcp:47800
    ../tools/venv/bin/python sim/bridge.py

Với bản debug của app (từ 2.0.0), chuyển app sang kênh giả lập:

    adb shell am start-foreground-service -n com.navhud.mapslogger/.HudService -a start --es transport tcp

Màn hình OLED ảo được lưu liên tục vào `build/live.png`.

## Biên dịch và nạp cho chip

    cd port/nrf51
    make             # ra build/navhud_full.hex (đã gộp SoftDevice)
    make info        # đọc đời chip, dung lượng flash/RAM qua mạch nạp
    make flash       # xoá chip và nạp
    make flash-app   # chỉ nạp lại firmware, giữ SoftDevice

Mạch nạp: loại nào pyOCD hỗ trợ đều được (CMSIS-DAP / DAPLink, ST-Link, J-Link). Nối SWDIO, SWCLK, GND, 3.3 V.

Dung lượng hiện tại: flash 25,8 KB trên 148 KB dành cho firmware; RAM 3,8 KB biến tĩnh + 4 KB ngăn xếp
trên 8,2 KB còn lại sau SoftDevice (chip 16 KB RAM).

## Cấu hình theo mạch: `port/nrf51/board_config.h`

| Mục | Mặc định | Khi nào đổi |
|---|---|---|
| `HUD_PIN_SCL`, `HUD_PIN_SDA` | P0.07, P0.30 | theo dây nối OLED |
| `HUD_OLED_I2C_ADDR` | 0x3C | module ghi 0x7A thì đổi thành 0x3D |
| `HUD_OLED_SH1106` | 1 (màn 1.3 inch) | đặt 0 nếu màn dùng SSD1306: dấu hiệu chọn sai là hình lệch 2 cột, có sọc rác ở mép |
| `HUD_OLED_ROTATE_180` | 0 | lắp ngược |
| `HUD_LFCLK_XTAL` | 0 | module có thạch anh 32.768 kHz thì đặt 1 (không bắt buộc) |
| `HUD_HFXO_32MHZ` | 0 | nạp xong không thấy phát Bluetooth: thử đặt 1 |

## Trình tự thử trên mạch thật

1. `make info`: cần chip 256 KB flash, từ 16 KB RAM, đời 3.
2. `make flash`. Điện thoại quét Bluetooth phải thấy thiết bị tên `NavHUD`.
3. Trong app gạt công tắc bật: dòng Thiết bị phải báo đã kết nối và hiện phiên bản firmware.
   Với bản debug, gửi lệnh `ping` qua adb (xem `../android-logger/README.md`): logcat thẻ `HudService` phải hiện
   dòng HUD gửi lại đúng nội dung. Dòng HELLO cho biết lý do khởi động, lỗi lần trước, tình trạng màn hình, ngăn xếp còn dư.
4. Lệnh `test` qua adb với chế độ 1 đến 5: sáng toàn bộ (điểm chết), lưu ảnh, khung viền (lệch cột), chữ (font), tốc độ (khung/giây).
5. Mở Google Maps chỉ đường: OLED phải hiện đúng chỉ dẫn như thông báo của Google Maps.
6. Chạy lâu: rút nguồn OLED rồi cắm lại, đi ra xa rồi quay lại, tắt bật Bluetooth điện thoại.
   Sau mỗi lần HUD phải tự hồi phục; dòng HELLO không được báo watchdog hay hardfault.

## Giao thức

Dịch vụ Nordic UART. Mỗi gói tối đa 20 byte: byte đầu là số thứ tự (bit 7 đánh dấu gói đầu bản tin).
Bản tin: loại (1) + độ dài (2) + nội dung + CRC16 (2). Mất gói, sai CRC hoặc quá 2 giây thì bỏ cả bản tin.

| Loại | Hướng | Nội dung |
|---|---|---|
| 0x01 PING / 0x81 PONG | app → HUD / HUD → app | HUD gửi lại nguyên nội dung, tối đa 64 byte |
| 0x02 HELLO_REQ / 0x82 HELLO | | phiên bản, lý do khởi động, mã lỗi, thống kê |
| 0x10 NAV | app → HUD | toàn bộ trạng thái: khoảng cách, tên đường, mô tả, thời gian còn lại, quãng đường, giờ đến, mã ảnh |
| 0x11 NAV_CLEAR | app → HUD | hết chỉ đường |
| 0x12 SPEED | app → HUD | km/h, 0xFF = không biết |
| 0x90 ICON_REQ / 0x20 ICON | HUD → app / app → HUD | HUD xin ảnh mũi tên 48x48 chưa có, app gửi 288 byte |
| 0x30 DISPLAY_TEST / 0xA0 TEST_RESULT | | chế độ thử 0..5, kết quả đo tốc độ vẽ |
| 0x31 SETTINGS | app → HUD | độ sáng |

App gửi lại toàn bộ trạng thái mỗi 5 giây, nên một bản tin bị rớt không làm HUD sai lâu.

## Thiết kế cho độ ổn định

- Mọi xử lý chạy trong vòng lặp chính; ngắt chỉ đặt cờ. Không cấp phát động, không ghi flash, không ghép đôi.
- Watchdog 4 giây. Lỗi nghiêm trọng thì ghi mã lỗi rồi reset, mã lỗi được báo lên app ở lần kết nối sau.
- I2C tự viết, mỗi byte có giới hạn thời gian. OLED lỗi thì gỡ kẹt bus (9 xung clock) và khởi động lại màn mỗi giây.
- Vẽ lại toàn màn mỗi 5 giây và gửi lại cấu hình OLED mỗi 10 giây, để tự sửa nếu màn hình bị nhiễu hoặc sụt nguồn.
- Chống lưu ảnh: dịch hình 1 điểm ảnh mỗi phút, màn hình chờ đổi vị trí chữ, giảm sáng sau 60 giây, tắt sau 10 phút không kết nối.

## Giới hạn đã biết

- Ai ở gần cũng kết nối được vì không ghép đôi.
- Thời gian vẽ 24 ms mỗi khung mới chỉ tính thời gian truyền I2C 400 kHz; thời gian xử lý của chip sẽ đo trên mạch thật.
- Chip nRF51822 bản 128 KB flash (QFAB) không đủ chỗ cho SoftDevice S130.
