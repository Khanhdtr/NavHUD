# Lịch sử thay đổi của app Android

Số phiên bản theo dạng chính.phụ.vá. Mỗi bản phát hành có một nhãn git `app-v<số phiên bản>`.

## 2.1.0

- Thêm thiết bị nhận thứ hai: đồng hồ Galaxy Fit3 (firmware đã vá bằng fit3-toolkit, app NavHUD .f3x trong thư mục fit3/).
  Màn hình chính có hai công tắc chọn nơi nhận: mạch HUD (OLED) và đồng hồ; dùng một hoặc cả hai.
- Đồng hồ nhận bản tin qua kết nối GATT của Galaxy Wearable (dịch vụ phụ kiện Samsung, dịch vụ số 25, chỉ ghi, không đọc).
  Nội dung giống bản tin gửi mạch HUD (NAV, NAV_CLEAR, SPEED); ảnh mũi tên 48x48 chia hai phần và gửi lại mỗi 10 giây.
- Mạch HUD vẫn hoạt động y như 2.0.0; giao thức với mạch không đổi.

## 2.0.0

Bản dùng hằng ngày, thay cho bản thử nghiệm 1.x.

- Đổi tên app thành NavHUD, biểu tượng mới.
- Màn hình chính chỉ còn một công tắc bật tắt, mặc định tắt, kèm tình trạng kết nối thiết bị,
  thời gian chạy nền, phiên bản firmware của thiết bị và phiên bản app.
- Khi bật, app chạy nền như một kết nối VPN: thông báo thường trực hiện tình trạng, thời gian đã chạy và nút Tắt.
  Công tắc nhớ vị trí; dịch vụ tự chạy lại nếu bị hệ thống dừng.
- Lần mở đầu tiên app lần lượt xin các quyền cần thiết. Gạt bật khi thiếu quyền bắt buộc sẽ hỏi lại.
- Hỗ trợ Android 15 trở lên: giao diện tràn viền, quy tắc mới của dịch vụ chạy nền.
- Thêm bản release. Dịch vụ không còn mở ra cho app khác ở bản release.
- Bỏ: màn hình log, ghi log thông báo ra tệp, giả lập GPS, các nút thử màn hình trên giao diện.
  Kênh nối bộ giả lập và lệnh thử qua adb chỉ còn ở bản debug.
- Giao thức với thiết bị không đổi so với 1.0.0.

## 1.0.0

Nhãn `app-v1.0.0`. Bản thử nghiệm tên Maps Logger.

- Đọc và ghi log thông báo chỉ đường của Google Maps.
- Kết nối thiết bị qua Bluetooth LE hoặc bộ giả lập, khung log, các nút thử màn hình.
- Giả lập di chuyển bằng GPS giả.
