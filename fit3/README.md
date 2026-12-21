# NavHUD trên Galaxy Fit3

Nhánh song song với mạch OLED: cùng app Android, cùng nội dung chỉ đường, nhưng hiện trên đồng hồ Samsung Galaxy Fit3
(SM-R390) nhờ bộ công cụ cộng đồng [yksen/fit3-toolkit](https://github.com/yksen/fit3-toolkit).

Không chính thức, không liên quan Samsung. Đồng hồ phải đang chạy đúng firmware **R390XXU0AZA3**. Lần nạp đầu tiên
phải khôi phục cài đặt gốc đồng hồ. Đọc `docs/legal.md` và `docs/howto.md` của toolkit trước khi nạp.

## Cách hoạt động

```
Google Maps ──thông báo──▶ app NavHUD (Android) ──GATT, dịch vụ phụ kiện Samsung──▶ Galaxy Fit3
                                                     (khung trên dịch vụ số 25,        │ firmware bỏ qua, giữ trong RAM vài giây
                                                      điện thoại chỉ ghi, không đọc)   ▼
                                                                              app NavHUD.f3x quét RAM mỗi 100 ms, vẽ màn hình
```

- Đồng hồ: `app/navhud.c` là một app `.f3x` (≤ 32 KB, không biến toàn cục, không libc), cài vào Application Hub của
  toolkit (Hub thay cho mục World Clock). Chỉ chạy khi người dùng mở; đang mở thì giữ màn hình luôn sáng; thoát là dừng hẳn.
  Cập nhật app sau này = build `.f3x` mới và cài đè, không cần nạp lại firmware.
- Điện thoại: app `android-logger` 2.1.0 có thêm công tắc "Đồng hồ Galaxy Fit3". Bản tin NAV / NAV_CLEAR / SPEED
  giống hệt bản tin gửi mạch OLED; ảnh mũi tên 48×48 chia hai phần (đồng hồ không hỏi lại được nên gửi lại mỗi 10 giây).
- Chữ: font Roboto riêng nhúng trong app (có đủ chữ Việt), vì font sẵn trong firmware chỉ có ASCII. Ký tự không có
  trong font bị thay bằng `?` để không làm đồng hồ treo.

Màn hình mẫu từ bộ mô phỏng (chạy đúng mã LVGL của firmware thật) nằm trong `build/shots/`:
chờ điện thoại, chỉ đường, tên đường dài, mất liên lạc, đã nối nhưng chưa chỉ đường.

Bố cục màn hình chỉ đường giống mạch OLED (quyết định 2026-12-21): mũi tên 144×144 (ảnh 48×48 của Maps phóng 3 lần),
khoảng cách bằng số lớn 100 px + đơn vị, và một ô chữ 3 dòng ở dưới: tên đường, không có thì mô tả. Tốc độ, thời gian còn lại,
quãng đường và giờ đến vẫn được điện thoại gửi nhưng không hiện. Cỡ ảnh app gần kín 32 KB (font chiếm phần lớn): muốn chữ to
hơn phải bớt ký tự trong `tools/mkfonts.py`.

## Thư mục

| Đường dẫn | Nội dung |
| --- | --- |
| `app/navhud.c` | App trên đồng hồ |
| `app/gen/num.h`, `app/gen/txt.h` | Font sinh ra từ Roboto (số 72 px; chữ 24 px có tiếng Việt) |
| `app/icon.png` | Biểu tượng 64×64 trong Hub (tự vẽ nếu thiếu) |
| `tools/mkfonts.py` | Sinh hai font trên |
| `tools/build.py` | Build `build/navhud.f3x` |
| `emu/shots.py` | Bộ kiểm tra trên mô phỏng + chụp ảnh màn hình |
| `build/navhud.f3x` | File cài lên đồng hồ |

Công cụ bên ngoài nằm ở `/Users/minibot/Documents/tools/`:
`fit3-toolkit/` (bản clone, kèm `.venv`), `fit3-toolkit/local/firmware/stock-aza3.bin` (firmware gốc, SHA-256
`25e692ba…998a`), `fit3-toolkit/local/re/main-stock.bin` (phần mã chính trích ra cho bộ mô phỏng), `fit3-toolkit-v0.2.0.apk`
(app toolkit cho điện thoại, đã đối chiếu SHA-256), `fonts/Roboto-Medium.ttf`. Trình dịch `arm-none-eabi-gcc` cài bằng Homebrew.

## Build

Chạy từ thư mục `fit3/`. `TK` là thư mục toolkit.

    TK=/Users/minibot/Documents/tools/fit3-toolkit

    # 1. (chỉ khi đổi cỡ chữ hoặc font) sinh lại font
    NUM_SIZE=72 TXT_SIZE=24 $TK/.venv/bin/python -I tools/mkfonts.py $TK /Users/minibot/Documents/tools/fonts/Roboto-Medium.ttf app/gen

    # 2. build app -> build/navhud.f3x (in ra cỡ ảnh, giới hạn 32768 byte)
    $TK/.venv/bin/python -I tools/build.py $TK

    # 3. kiểm tra trên mô phỏng: 16 phép thử, ảnh ra build/shots/ (mất vài phút)
    $TK/.venv/bin/python -I emu/shots.py $TK

Bước 3 bơm bản tin vào đúng vùng RAM mà firmware giữ khung Bluetooth, bọc trong khung Samsung y như điện thoại ghi,
rồi gọi hàm nhịp của app như đồng hồ thật. Kết quả mong đợi: `16/16 passed`.

Kiểm tra phép vá firmware trên Mac (không bắt buộc; app trên điện thoại làm đúng việc này ở bước Build):

    cd $TK
    .venv/bin/python -I src/build_firmware.py local/firmware/stock-aza3.bin /tmp/hub.bin
    .venv/bin/python -I src/firmware/validate_fwd.py /tmp/hub.bin     # mọi dòng phải "ok"

## Nạp và cài (làm tay)

Khuyên dùng app Android của toolkit; nó nạp firmware và cài `.f3x` qua Bluetooth, không cần máy tính có Bluetooth.

1. Trên điện thoại thử (Note 10+): tắt **tự cập nhật phần mềm đồng hồ** trong Galaxy Wearable.
   Cài APK của toolkit từ trang Releases (đối chiếu SHA-256 ghi trong ghi chú phát hành).
2. Chép `build/navhud.f3x` và `stock-aza3.bin` sang điện thoại (`adb push … /sdcard/Download/`).
3. App toolkit, tab Setup, đi hết từ trên xuống: Prepare (chọn `stock-aza3.bin`) → Factory reset → Connect → Options
   (để mặc định) → Build → Install. Ở bước Build app tự vá firmware gốc ngay trên điện thoại.
   Đã bắt đầu cài thì không huỷ được; đồng hồ phải còn trên 50% pin.
4. Tab Apps: chọn `navhud.f3x`. Trên đồng hồ, mục World Clock đã thành Application Hub, trong đó có NavHUD.
5. Cài `android-logger` 2.1.0, bật công tắc "Đồng hồ Galaxy Fit3" (tắt "Mạch HUD" nếu không dùng mạch), gạt bật.
   Mở NavHUD trên đồng hồ: màn hình "Chờ điện thoại…" rồi "Đã kết nối" khi điện thoại nối được.
6. Khi chuyển sang máy chính (Mi 15 Pro): đổi điện thoại trong Galaxy Wearable buộc khôi phục gốc đồng hồ; firmware
   đã vá vẫn còn nhưng app cài thêm bị xoá, làm lại bước 4 trên máy mới (cài APK toolkit ở máy mới, không cần nạp lại).

## Thử không cần đồng hồ

Điện thoại thật tạo đúng các khung nó sẽ ghi sang đồng hồ (bản debug của app, lệnh qua adb), rồi bộ mô phỏng bơm nguyên
các byte đó vào mã app của đồng hồ. Kiểm tra được toàn bộ phần mã hoá trên điện thoại và phần giải mã, vẽ trên đồng hồ;
chỉ không kiểm tra được đường Bluetooth thật.

    adb logcat -c
    adb shell am start-foreground-service -n com.navhud.mapslogger/.HudService -a fit3dump
    adb logcat -d -s HudService | grep "fit3" > /tmp/fit3dump.log        # 4 dòng "fit3 frame <hex>": 2 phần ảnh, NAV, SPEED
    $TK/.venv/bin/python -I emu/shots.py $TK --replay /tmp/fit3dump.log   # in nội dung các nhãn, ảnh build/shots/replay.png

Nếu Google Maps đang chỉ đường thật trên điện thoại thì lệnh dùng chỉ dẫn thật; không thì dùng một bộ mẫu có mũi tên vẽ sẵn.

## Giao thức điện thoại → đồng hồ

Bản tin NavHUD: `"NHD1"` · SEQ u16 · TYPE u8 · LEN u16 · PAYLOAD · CRC16-CCITT (little-endian, tính từ TYPE hết PAYLOAD).
Loại: `0x10` NAV (TLV như `firmware/core/hud_proto.h`: 1 khoảng cách, 2 tên đường, 3 mô tả, 4 thời gian còn lại,
5 quãng đường còn lại, 6 giờ đến, 7 hash ảnh u32), `0x11` NAV_CLEAR, `0x12` SPEED u8 (0xFF = không rõ),
`0x21` ICON_PART (hash u32, 48, 48, phần, 2, 144 byte ảnh 1 bit).

Khung Samsung bọc ngoài: `L L` · `00 00 19 19` · bản tin · CRC16-ARC (big-endian). Mỗi khung một lần ghi GATT lên
đặc tính `63e30bad-…` của dịch vụ `0x1A1A`, thân ≤ 255 byte, vài khung mỗi giây là tối đa.

Đồng hồ: loại trùng theo (SEQ, CRC) với cửa sổ 32; im lặng 15 s thì nhận lại từ đầu; 30 s không có bản tin thì hiện
"Mất liên lạc điện thoại". Điện thoại nhớ SEQ qua các lần mở app để không bị coi là bản tin cũ.

## Chưa làm / chưa thử được

- Đã chạy trên đồng hồ thật (2026-12-21, Note 10+): chỉ đường hiện đúng. Hai điều rút ra:
  - BLE chỉ cho thoả thuận MTU một lần mỗi kết nối. Galaxy Wearable đã thoả thuận 517 nên lần xin của app điện thoại bị đồng hồ trả lời
    `INVALID PDU`; app coi đó là MTU 517 (trước đó coi là 23 và bỏ mọi khung lớn, đồng hồ chỉ hiện "Đã kết nối").
  - Hàm `wm_touch_keepalive` (gọi mỗi nhịp) chỉ giữ màn hình được một lúc: sau một thời gian không chạm thật, màn hình vẫn tắt. App chuyển sang
    `wm_set_screen_off_disabled(1)` khi mở và trả về 0 khi thoát. Chưa đo thời lượng pin khi màn hình sáng liên tục.
- Chưa thử trên đồng hồ: thời gian bản tin còn trong RAM khi màn hình tắt lâu, hành vi khi Wearable mất kết nối rồi nối lại.
- Mi 15 Pro (HyperOS): chưa thử; app toolkit và Galaxy Wearable đều cần quyền chạy nền và tự khởi chạy.
- Cỡ ảnh còn dư khoảng 6 KB trong giới hạn 32 KB; muốn thêm chữ (ví dụ chữ hoa có dấu hiếm) phải sinh lại font và xem lại cỡ.
