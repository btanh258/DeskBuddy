# Kiểm tra trên board thật

| Phần | Cách kiểm tra |
| --- | --- |
| Khởi động | Nạp qua USB. Mở serial 115200, cấp nguồn lại, kiểm tra màn hình hiển thị và đúng chiều. |
| Cảm ứng và loa | Vuốt hai chiều, thử các nút và công tắc, chỉnh độ sáng, chạy đếm ngược đến hết. |
| Mạng lỗi | Ngắt Wi-Fi hoặc tắt máy in trong khi đang chạy đếm ngược. Thử vuốt và bấm nút, rồi khôi phục mạng. Ngắt NTP lúc khởi động và kiểm tra trạng thái chờ, sau đó cho đồng bộ muộn trong ngày. |
| Home | Khi NTP và Internet hoạt động, đối chiếu giờ, AQI, dự báo theo giờ và bảy ngày. Dùng cấu hình `auto` và một múi giờ IANA khác để kiểm tra mốc giờ. |
| Timer | Thử tạm dừng, tiếp tục, hủy và reset. Đặt báo thức gần giờ hiện tại. Khởi động lại để kiểm tra lịch đã lưu. |
| Lights | Đổi trạng thái từ thiết bị và từ app Tuya. Kiểm tra bóng, công tắc và số điện trên ổ cắm, bao gồm khi thiết bị offline. |
| Printer | Dùng bản in thử và ổ cắm thử để kiểm tra Pause/Resume/Cancel. Xác nhận lệnh tắt bị chặn khi máy đang in, đang Pause hoặc lệnh đã hết hạn. Khi máy in offline nhưng ổ cắm còn online, chạm hai lần để tắt. Kiểm tra 401/403 và HTTPS với CA nội bộ. |
| Work | Chạy và dừng phiên. Kiểm tra nhắc đến hạn, snooze, báo muộn với nút Dismiss và số cốc sau reboot. Kiểm tra thêm khi đổi ngày trong lúc hoãn. |
| Cổng cấu hình | Mở Wi-Fi setup, xác nhận WPA và key trên màn hình. Đổi IP hoặc khóa, thử lưu và reboot. Thử Disable, bật lại rồi Clear cấu hình Xiaomi. |
| OTA | Dùng board dự phòng. Kiểm tra Web OTA trong cửa sổ 5 phút và GitHub OTA. Thử gói hợp lệ, sai chữ ký, sai board, tải dở và mất nguồn trước xác nhận boot. Kiểm tra cấu hình sau khi thử một vòng rollback. |
