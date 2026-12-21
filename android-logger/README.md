# NavHUD cho Android

App đọc chỉ dẫn đường đi từ thông báo của Google Maps và gửi sang thiết bị NavHUD qua Bluetooth LE.

Phiên bản hiện tại: 2.1.0. Lịch sử thay đổi ở [CHANGELOG.md](CHANGELOG.md).
Bản 1.x (Maps Logger, có màn hình log và các nút thử) nằm ở nhãn `app-v1.0.0`.

## Cách dùng

<img src="../docs/images/app_v2.png" width="300" alt="Màn hình chính của NavHUD">

Màn hình chính chỉ có một công tắc.

- Gạt bật: app chạy nền, tìm thiết bị NavHUD và giữ kết nối, kể cả khi đã đóng app hoặc tắt màn hình.
  Thanh thông báo hiện "NavHUD đang bật" kèm tình trạng kết nối, thời gian đã chạy và nút Tắt.
- Gạt tắt: ngắt kết nối và dừng chạy nền. Mặc định sau khi cài là tắt.
- Thẻ "Gửi chỉ đường tới": hai công tắc chọn nơi nhận, mạch HUD (OLED) và đồng hồ Galaxy Fit3; bật một hoặc cả hai.
  Mặc định chỉ mạch HUD. Đổi lúc đang chạy thì dịch vụ tự nối lại theo lựa chọn mới.
- Bên dưới: tình trạng kết nối từng thiết bị, thời gian chạy nền, phiên bản firmware của mạch, phiên bản app.

Công tắc nhớ vị trí. Nếu hệ thống dừng app lúc đang bật, dịch vụ tự chạy lại; nếu không tự chạy lại được
thì lần mở app kế tiếp sẽ chạy lại.

## Đồng hồ Galaxy Fit3

Đồng hồ phải đã nạp firmware của fit3-toolkit và cài app NavHUD.f3x (xem [../fit3/README.md](../fit3/README.md)),
và đã ghép đôi với điện thoại qua Galaxy Wearable. App tìm trong danh sách thiết bị đã ghép đôi một máy tên bắt đầu bằng
"Galaxy Fit3" rồi nối GATT; Galaxy Wearable vẫn hoạt động song song vì Android dùng chung một kết nối.
App chỉ ghi bản tin lên đồng hồ, không đọc, không trả lời gì. Trên đồng hồ phải mở app NavHUD thì mới thấy chỉ đường.

## Quyền

Lần mở đầu tiên app lần lượt xin:

| Quyền | Dùng để | Bắt buộc |
| --- | --- | --- |
| Thiết bị ở gần (Bluetooth) | Tìm và kết nối thiết bị | Có |
| Truy cập thông báo | Đọc chỉ dẫn của Google Maps | Có |
| Vị trí | Lấy tốc độ từ GPS. Máy trước Android 12 còn cần để quét Bluetooth | Không, thiếu thì không có tốc độ |
| Thông báo | Hiện trạng thái chạy nền | Không |
| Bỏ tối ưu hoá pin | Không bị ngắt khi tắt màn hình | Không, nhưng nên cấp |

Thiếu quyền bắt buộc thì gạt công tắc sẽ hỏi lại và dẫn tới đúng trang cài đặt.

Lưu ý khi cài bằng tệp apk (không qua adb) trên Android 13 trở lên: mục "Truy cập thông báo" có thể bị khoá mờ.
Vào Thông tin ứng dụng của NavHUD, mở menu ba chấm, chọn "Cho phép cài đặt bị hạn chế", rồi bật lại.

Trên máy Xiaomi (HyperOS) cần tự cấp thêm trong phần cài đặt của máy: Tự khởi chạy, và Tiết kiệm pin đặt là Không hạn chế.

## Điều kiện phía Google Maps

- Google Maps phải được phép hiện thông báo. Nếu tắt, chỉ dẫn không ra tới hệ thống và app không nhận gì.
- Google Maps không được hạn chế hoạt động nền, nếu không thông báo chỉ đường bị gỡ khoảng 60 giây sau khi Maps xuống nền.
- Đang chỉ đường thật (đã bấm Bắt đầu), không phải chỉ xem lộ trình.

## Build và cài

Chuẩn bị, chạy một lần cho mỗi cửa sổ terminal (đường dẫn trên macOS):

    cd android-logger
    export JAVA_HOME="/Applications/Android Studio.app/Contents/jbr/Contents/Home"
    export ANDROID_HOME="$HOME/Library/Android/sdk"
    export PATH="$ANDROID_HOME/platform-tools:$PATH"

Build apk:

    ./gradlew :app:assembleRelease                      # bản release
    ./gradlew :app:assembleDebug                        # bản debug
    ./gradlew :app:assembleRelease :app:assembleDebug   # cả hai
    ./gradlew clean                                     # xoá kết quả build cũ

| Bản | Tệp | Dùng khi |
| --- | --- | --- |
| release | `app/build/outputs/apk/release/app-release.apk` | Dùng hằng ngày |
| debug | `app/build/outputs/apk/debug/app-debug.apk` | Phát triển: có thêm kênh nối bộ giả lập và điều khiển qua adb |

Cài qua cáp USB (điện thoại đã bật Gỡ lỗi USB; máy Xiaomi bật thêm Cài đặt qua USB):

    adb devices
    adb install -r app/build/outputs/apk/release/app-release.apk
    adb install -r app/build/outputs/apk/debug/app-debug.apk

Hai bản cùng tên gói `com.navhud.mapslogger` và cùng ký bằng khoá debug của máy build, nên cài đè lên nhau
và đè lên bản 1.x được. Apk build trên máy khác thì phải gỡ bản cũ trước.

Máy Xiaomi ROM nội địa Trung Quốc khi cài tệp apk sẽ cảnh báo "Couldn't find ICP registration info": bấm **Install**.

Yêu cầu: Android 8.0 trở lên. Đã thử trên Android 12 (máy thật) và Android 15 (máy ảo).

## Công cụ của bản debug

Bản debug mở dịch vụ cho adb và ghi log ra logcat (thẻ `HudService`, `HudBle`). Bản release không có các thứ này.

Hướng dẫn chạy thử từng bước khi chưa có phần cứng, kèm cách xử lý lỗi:
[../firmware/README.md](../firmware/README.md#chạy-thử-không-cần-phần-cứng).

Nối bộ giả lập firmware trên máy tính qua cáp USB (xem [../firmware/README.md](../firmware/README.md)):

    adb reverse tcp:47800 tcp:47800
    adb shell am start-foreground-service -n com.navhud.mapslogger/.HudService -a start --es transport tcp

Thử thiết bị:

    adb shell am start-foreground-service -n com.navhud.mapslogger/.HudService -a ping --es text xin_chao
    adb shell am start-foreground-service -n com.navhud.mapslogger/.HudService -a test --ei mode 4
    adb shell am startservice -n com.navhud.mapslogger/.HudService -a stop
    adb shell am start-foreground-service -n com.navhud.mapslogger/.HudService -a fit3dump   # in hex các khung gửi đồng hồ Fit3 (xem ../fit3/README.md)

Chế độ thử màn hình: 0 thoát, 1 sáng toàn bộ, 2 lưu ảnh, 3 khung viền, 4 chữ, 5 tốc độ vẽ.

## Cấu trúc mã

| Tệp | Vai trò |
| --- | --- |
| `MainActivity.kt` | Công tắc, hiển thị trạng thái, chuỗi xin quyền |
| `HudService.kt` | Dịch vụ chạy nền: bắt tay với thiết bị, gửi chỉ dẫn, thông báo trạng thái |
| `HudTransport.kt` | Kênh Bluetooth LE (Nordic UART Service) |
| `Fit3Link.kt` | Đường ghi GATT sang đồng hồ Galaxy Fit3 (dịch vụ phụ kiện Samsung) |
| `Fit3Proto.kt` | Bản tin NavHUD và khung Samsung cho đồng hồ |
| `HudProto.kt` | Giao thức, phải khớp với `firmware/core/hud_proto.h` |
| `MapsNotificationListener.kt` | Đọc và tách thông báo chỉ đường của Google Maps |
| `NavState.kt` | Chỉ dẫn mới nhất, dùng chung giữa hai dịch vụ |
| `src/debug`, `src/release` | `DevHooks`: công cụ thử nghiệm ở bản debug, rỗng ở bản release |
