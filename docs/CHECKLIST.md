# Kiểm tra trên board thật

| Phần | Cách kiểm tra |
| --- | --- |
| Khởi động | Nạp qua USB. Mở serial 115200, cấp nguồn lại, kiểm tra màn hình hiển thị và đúng chiều. |
| Cảm ứng và loa | Vuốt hai chiều, thử các nút và công tắc, chỉnh độ sáng, chạy đếm ngược đến hết. |
| Mạng lỗi | Ngắt Wi-Fi hoặc tắt máy in trong khi đang chạy đếm ngược. Thử vuốt và bấm nút, rồi khôi phục mạng. |
| Home | Khi NTP và Internet hoạt động, đối chiếu giờ, AQI, dự báo theo giờ và bảy ngày. |
| Timer | Thử tạm dừng, tiếp tục, hủy và reset. Đặt báo thức gần giờ hiện tại. Khởi động lại để kiểm tra lịch đã lưu. |
| Lights | Đổi trạng thái từ thiết bị và từ app Tuya. Kiểm tra bóng, công tắc và số điện trên ổ cắm, bao gồm khi thiết bị offline. |
| Printer | Với một bản in thử, đối chiếu tiến độ và nhiệt độ. Thử Pause/Resume và kiểm tra Cancel đòi xác nhận. |
| Work | Chạy và dừng phiên. Kiểm tra nhắc đến hạn, snooze, xác nhận thuốc và số cốc nước sau khi khởi động lại. |
| Web OTA | Thử truy cập trước khi mở cập nhật, rồi mở cửa sổ trên board, nhập mã và nạp đúng binary CYD. Sau khi reboot kiểm tra phiên bản. |
