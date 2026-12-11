# Maps Logger

App Android tối giản: nghe notification dẫn đường của Google Maps, ghi log và hiển thị giá trị.

## Build và cài

    export JAVA_HOME="/Applications/Android Studio.app/Contents/jbr/Contents/Home"
    ./gradlew :app:assembleDebug
    adb install -r app/build/outputs/apk/debug/app-debug.apk
    adb shell cmd notification allow_listener com.navhud.mapslogger/com.navhud.mapslogger.MapsNotificationListener

## Điều kiện bắt buộc trên máy

- Google Maps phải được phép hiện thông báo (Cài đặt > Ứng dụng > Maps > Thông báo > Hiện thông báo). Nếu tắt, notification dẫn đường không ra tới hệ thống và app không nhận gì.
- Google Maps KHÔNG được hạn chế hoạt động nền (Cài đặt > Ứng dụng > Maps > Pin > Không hạn chế).
  Nếu bị hạn chế, ngay khi Maps xuống nền Android rút foreground service, khoảng 60 giây sau
  notification bị gỡ dù Maps vẫn dẫn đường. Kiểm tra: `adb shell appops get com.google.android.apps.maps RUN_ANY_IN_BACKGROUND`
  phải là allow. Sửa nhanh: `adb shell appops set com.google.android.apps.maps RUN_ANY_IN_BACKGROUND allow`.
- Đang chỉ đường thật (đã bấm Bắt đầu), không phải chỉ xem lộ trình.

## File log trên máy

    /sdcard/Android/data/com.navhud.mapslogger/files/logs/
      raw_YYYYMMDD.log      toàn bộ notification Maps: id, flags, channel, mọi extras, ảnh icon dạng ASCII
      parsed_YYYYMMDD.jsonl mỗi dòng một JSON: distToNext, road, roadDesc, ete, totalDist, eta, iconHash
      icons/<hash>.png      icon mũi tên 64x64

Kéo về máy tính:

    adb pull /sdcard/Android/data/com.navhud.mapslogger/files/logs ./logs-sample

## Giả lập di chuyển (mock GPS)

Cấp quyền một lần:

    adb shell appops set com.navhud.mapslogger android:mock_location allow
    adb shell pm grant com.navhud.mapslogger android.permission.ACCESS_FINE_LOCATION

Trong app: nhập điểm đến lat,lng (điểm đi để trống sẽ lấy vị trí hiện tại), chọn km/h, bấm "Chạy giả lập",
rồi bấm "Mở Maps" để Google Maps chỉ đường tới cùng điểm đến. Tuyến đường lấy từ máy chủ OSRM công cộng
(cần mạng). Bấm "Dừng giả lập" để trả lại GPS thật.

Quan sát thực tế: Google Maps đăng lại notification khoảng mỗi giây kể cả khi nội dung không đổi,
nên phía HUD cần so sánh với lần trước để bỏ trùng.

## Kết nối HUD

Khu "HUD" trong app:

- "Kết nối HUD": tìm thiết bị Bluetooth tên NavHUD và giữ kết nối bằng dịch vụ chạy nền. Mất sóng thì tự nối lại.
- "Nối giả lập": khi chưa có mạch, nối tới bộ giả lập firmware trên máy tính qua cáp USB
  (xem `../firmware/README.md`).
- "Gửi thử": gửi một câu lên HUD, HUD gửi ngược lại, kết quả hiện trong khung log.
- "Thử màn": các chế độ thử OLED.
- Khung log xám là khung tạm cho giai đoạn thử nghiệm.

Điều khiển bằng adb khi cần tự động hoá:

    adb shell am start-foreground-service -n com.navhud.mapslogger/.HudService -a start --es transport ble
    adb shell am start-foreground-service -n com.navhud.mapslogger/.HudService -a ping --es text xin_chao
    adb shell am start-foreground-service -n com.navhud.mapslogger/.HudService -a test --ei mode 4
    adb shell am start-foreground-service -n com.navhud.mapslogger/.HudService -a stop

