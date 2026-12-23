# Kiểm tra trên board thật

| Phần | Cách kiểm tra |
| --- | --- |
| Khởi động | Nạp qua USB. Mở serial 115200, cấp nguồn lại, kiểm tra màn hình hiển thị và đúng chiều. |
| Cảm ứng và loa | Chạm tâm và bốn góc ở cả hai hướng xoay, vuốt ngang và giữ nút. Khi màn hình ngủ, lần chạm đánh thức không được kích hoạt nút. Cho Timer hết giờ khi đang ngủ, kiểm tra màn hình sáng và có thể bấm Stop bằng một tay trên bàn. |
| Tiết kiệm pin | Trên cùng board và điện áp cấp, ghi dòng trung bình khi màn hình sáng với Nest rảnh, sáng khi đang phát, đèn nền tắt và ngủ sâu. Ghi độ sáng, thời lượng lấy mẫu và trạng thái máy in. |
| Nest Mini | Khi đang phát, ngắt rồi nối lại loa. Tắt màn hình trong lúc dò loa rồi chạm để thức. Bật HTTPS cho Moonraker, kiểm tra trạng thái bài hát và máy in cùng cập nhật, thao tác điều khiển đúng phiên. |
| Nest Mini và Web OTA | Khi loa đang phát qua Cast, mở Web OTA, xác nhận điều khiển tạm dừng. Đóng Web OTA, về Trang chủ và kiểm tra lại tiêu đề, phát/tạm dừng và âm lượng. |
| GOFA HUD | Khi xe đỗ, giữ Trang chủ, kiểm tra MAC, ghép nối và nhận dữ liệu. Thử ngắt luồng tốc độ 5 giây trong khi BLE còn kết nối rồi gửi lại. Ngắt hẳn Bluetooth và kiểm tra máy quảng bá lại. |
| Âm báo HUD | Dùng dữ liệu thử trên bàn với giới hạn 60 và các mốc 59, 60, 61 rồi 60 km/h. Kiểm tra chỉ 61 kích hoạt chu kỳ 400 ms. Thử tắt tiếng, mất dữ liệu, ngắt BLE và Thoát giữa lúc có cảnh báo. |
| Sau khi thoát HUD | Xác nhận trở về Trang chủ, Wi-Fi, dự báo, AQI, Cast và Tìm bản mới hoạt động trở lại. Xem [header chẩn đoán](GOFA.md#chẩn-đoán-qua-wi-fi) trước khi khởi động lại. |
| Nhắc thuốc trong giấc ngủ | Đặt liều trong khung ngủ và thử hoãn 10 phút. Kiểm tra thiết bị thức trước từng mốc và chỉ báo một lần trước khi xử lý. |
| Wi-Fi dự phòng | Lưu mạng A, cấu hình mạng dự phòng B và tắt A lúc khởi động. Thử cả khi B hoạt động và khi B mất mạng. Khôi phục A, khởi động lại và xác nhận máy kết nối A. |
| Mạng lỗi | Ngắt Wi-Fi hoặc tắt máy in trong khi đang chạy đếm ngược. Thử vuốt và bấm nút, rồi khôi phục mạng. Ngắt NTP lúc khởi động và kiểm tra trạng thái chờ, sau đó cho đồng bộ muộn trong ngày. |
| Home | Khi NTP và Internet hoạt động, đối chiếu giờ, AQI, dự báo theo giờ và bảy ngày. Dùng cấu hình `auto` và một múi giờ IANA khác để kiểm tra mốc giờ. |
| Timer | Thử tạm dừng, tiếp tục, hủy và reset. Đặt báo thức gần giờ hiện tại. Khởi động lại để kiểm tra lịch đã lưu. |
| Lights | Đổi trạng thái từ thiết bị và từ app Tuya. Kiểm tra bóng, công tắc và số điện trên ổ cắm, bao gồm khi thiết bị offline. Trên bóng Bedroom đang bật, thử bốn mốc Off timer, hủy lịch, rồi đặt lại một mốc và ngắt Wi-Fi của DeskBuddy sau khi bóng xác nhận. |
| Printer | Dùng bản in thử và ổ cắm thử để kiểm tra Pause/Resume/Cancel. Xác nhận lệnh tắt bị chặn khi máy đang in, đang Pause hoặc lệnh đã hết hạn. Thử đầu in 180°C, dữ liệu nhiệt thiếu và mất Moonraker khi ổ cắm còn online. Trong cả ba ca, ổ cắm phải giữ điện từ mọi đường điều khiển. Kiểm tra 401/403 và HTTPS với CA nội bộ. |
| Work | Chạy và dừng phiên. Kiểm tra nhắc đến hạn, snooze, báo muộn với nút Dismiss và số cốc sau reboot. Kiểm tra thêm khi đổi ngày trong lúc hoãn. |
| Cổng cấu hình | Mở Wi-Fi setup, xác nhận WPA và key trên màn hình. Đổi IP hoặc khóa, thử lưu và reboot. Thử Disable, bật lại rồi Clear cấu hình Xiaomi. |
| OTA | Dùng board dự phòng. Kiểm tra Web OTA trong cửa sổ 5 phút và GitHub OTA. Thử gói hợp lệ, sai chữ ký, sai board, tải dở và mất nguồn trước xác nhận boot. Kiểm tra cấu hình sau khi thử một vòng rollback. |
