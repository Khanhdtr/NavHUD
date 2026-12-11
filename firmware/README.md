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

## Màn hình chỉ đường

Chỉ hiện ba thứ: mũi tên hướng rẽ, khoảng cách tới chỗ rẽ bằng số lớn, và tên đường (dài thì chạy ngang).
Thời gian, giờ đến, quãng đường còn lại và tốc độ vẫn được app gửi lên nhưng không vẽ.
Bố cục nằm ở `core/hud_ui.c`.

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

Không cần chip, màn OLED hay mạch nạp. Điện thoại chạy Google Maps thật, máy tính đóng vai thiết bị NavHUD.

    Google Maps trên điện thoại
      → app NavHUD bản debug
      → cáp USB (adb reverse, cổng 47800)
      → sim/bridge.py trên máy tính
      → build/hudsim: cùng mã lõi với firmware, kèm OLED ảo
      → build/live.png, xem bằng sim/oled.html

Kiểm tra được: app đọc Google Maps, giao thức, bố cục màn hình. Không kiểm tra được: Bluetooth, chip, OLED thật, việc nạp.

### Chuẩn bị, làm một lần

- Trên máy tính, tại thư mục gốc của dự án: `./scripts/setup_tools.sh`
- Trên điện thoại: bật Tuỳ chọn nhà phát triển và Gỡ lỗi USB, cắm cáp, chọn cho phép gỡ lỗi. Chỉ cắm một điện thoại.

Các lệnh dưới đây đều chạy trong thư mục `firmware`.

### Bước 1. Cài app bản debug

Chỉ làm lần đầu, sau khi sửa app, hoặc sau khi đã cài lại bản release.

    export JAVA_HOME="/Applications/Android Studio.app/Contents/jbr/Contents/Home"
    export ANDROID_HOME="$HOME/Library/Android/sdk"
    export PATH="$ANDROID_HOME/platform-tools:$PATH"
    ../android-logger/gradlew -p ../android-logger :app:assembleDebug
    adb install -r ../android-logger/app/build/outputs/apk/debug/app-debug.apk

Phải thấy `Success`. Mở app trên điện thoại, cấp đủ quyền, để công tắc tắt.

### Bước 2. Chạy bộ giả lập (terminal thứ nhất)

    make hudsim
    ../tools/venv/bin/python sim/bridge.py

Terminal in `cho dien thoai noi vao cong 47800 ...` và đứng yên ở đó. Giữ nguyên cửa sổ này.

### Bước 3. Nối điện thoại và mở màn hình (terminal thứ hai)

    adb reverse tcp:47800 tcp:47800
    open sim/oled.html
    adb shell am start-foreground-service -n com.navhud.mapslogger/.HudService -a start --es transport tcp

Terminal thứ nhất in `dien thoai da noi`. Trang vừa mở trong trình duyệt là màn OLED, hiện "Đã kết nối".
Nếu terminal thứ hai báo không có lệnh `adb` thì chạy dòng `export PATH` và `export ANDROID_HOME` ở bước 1.

### Bước 4. Chỉ đường

Mở Google Maps trên điện thoại, chọn điểm đến, bấm **Bắt đầu**. Màn OLED đổi theo thông báo chỉ đường.
Ngồi một chỗ thì chỉ dẫn gần như đứng yên. Muốn chỉ dẫn tự đổi theo đường đi, dùng app **Giả lập Map**
(project riêng tên `MapSimulator`, không nằm trong kho này) trên điện thoại thử: bấm Chạy giả lập, rồi
Mở Google Maps tới điểm đến, xong thì bấm Dừng.

### Dừng

    adb shell am startservice -n com.navhud.mapslogger/.HudService -a stop

Rồi bấm `Ctrl+C` ở terminal thứ nhất. Muốn quay về bản dùng hằng ngày:

    ../android-logger/gradlew -p ../android-logger :app:assembleRelease
    adb install -r ../android-logger/app/build/outputs/apk/release/app-release.apk

### Lệnh thử thêm khi đang nối

    adb shell am start-foreground-service -n com.navhud.mapslogger/.HudService -a ping --es text xin_chao
    adb shell am start-foreground-service -n com.navhud.mapslogger/.HudService -a test --ei mode 4
    adb logcat -s 'HudService:*'

`ping`: thiết bị gửi lại đúng nội dung. `test`: đổi số sau `mode` theo bảng. `logcat`: xem app gửi và nhận gì, `Ctrl+C` để thoát.

| mode | Màn hình |
|---|---|
| 0 | thoát chế độ thử |
| 1 | sáng toàn bộ, tìm điểm chết |
| 2 | thử lưu ảnh |
| 3 | khung viền, tìm lệch cột |
| 4 | chữ, kiểm tra font tiếng Việt |
| 5 | đo tốc độ vẽ, kết quả hiện trong logcat |

### Gặp lỗi

| Dấu hiệu | Nguyên nhân | Cách xử lý |
|---|---|---|
| `Requires permission not exported from uid ...` | Điện thoại đang cài bản release | Làm lại bước 1 |
| Không thấy màn OLED đâu | Bộ giả lập không tự mở cửa sổ | `open sim/oled.html` |
| Không thấy `dien thoai da noi` | Chưa chạy `adb reverse` (rút cáp là mất) hoặc chưa chạy lệnh nối | Làm lại bước 3 |
| `Address already in use` khi chạy `bridge.py` | Đã có một `bridge.py` đang chạy | Dùng cửa sổ đó, hoặc `pkill -f sim/bridge.py` rồi chạy lại |
| Đang thử thì gạt công tắc trong app | Công tắc chuyển app về Bluetooth | Chạy lại lệnh nối ở bước 3 |
| Đã nối nhưng không có chỉ dẫn | Chưa bấm Bắt đầu, Maps bị tắt thông báo, hoặc app chưa có quyền đọc thông báo | Kiểm tra ba mục đó |
| `more than one device/emulator` | Đang cắm nhiều thiết bị | Rút bớt |

### Kiểm thử tự động, không cần điện thoại

    make test        # 536 phép kiểm tra giao thức, có dò lỗi bộ nhớ
    make simtest     # 19 kịch bản trên bộ giả lập, gồm chạy 24 giờ ảo và phát lại nhật ký Maps thật
    make screens     # xuất ảnh các màn hình ra build/screens/
    open build/screens
    make check       # chạy test, simtest và build firmware cho chip

## Biên dịch và nạp cho chip

Lần đầu trên máy mới, tải công cụ vào `../tools` (chạy từ thư mục gốc của dự án):

    ./scripts/setup_tools.sh

Build tệp hex:

    cd firmware/port/nrf51
    make             # build firmware, ra hai tệp hex
    make clean       # xoá kết quả build cũ
    make size        # xem dung lượng flash/RAM

| Tệp | Nội dung | Nạp bằng |
|---|---|---|
| `build/navhud_full.hex` | SoftDevice S130 + firmware | `make flash` |
| `build/navhud.hex` | chỉ firmware | `make flash-app` |

Trình biên dịch có thể in cảnh báo `_close`, `_read`, `_write`, `_lseek is not implemented`; bỏ qua được.

Nạp qua mạch nạp SWD (vẫn đứng ở `firmware/port/nrf51`):

    ../../../tools/venv/bin/pyocd list    # xem máy tính đã nhận mạch nạp chưa
    make info                             # đọc đời chip, dung lượng flash/RAM
    make flash                            # xoá toàn bộ chip, nạp SoftDevice + firmware (lần đầu dùng lệnh này)
    make flash-app                        # chỉ nạp lại firmware, giữ SoftDevice đã có
    make erase                            # xoá trắng chip

`make flash` và `make flash-app` tự build trước khi nạp. Các lệnh nạp chưa được chạy trên mạch thật.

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
