# Nhật Quỹ trên LCD 320 × 240

![Mặt đồng hồ Nhật Quỹ dựng bằng LVGL](nhat-quy/lcd.png)

Hai giao diện Giấy son và Mực đêm dùng cùng bố cục. Chạm ngày để đổi lịch dương và lịch âm, chạm dải thời tiết để xem bốn giờ tiếp theo. Chọn Chi tiết để xem AQI, dự báo 24 giờ hoặc 7 ngày. Các mốc dự báo hiển thị dữ liệu thực từ dịch vụ thời tiết. Trường chưa có dữ liệu hiển thị hai dấu gạch.

Vuốt ngang giữa sáu trang chính hoặc mở Menu bằng biểu tượng bốn ô ở góc phải. Trong Thiết bị, chạm tên để mở trang chi tiết, chạm nút trạng thái để bật/tắt. Khi tạm dừng, hủy lệnh in hoặc tắt nguồn máy in, hộp thoại cho phép quay lại hoặc xác nhận. Firmware kiểm tra lại trạng thái thiết bị trước khi gửi lệnh.

Trong **Cài đặt → Màn hình và âm thanh**, chạm Giao diện để chuyển Tự động → Giấy son → Mực đêm. Chế độ tự động bắt đầu ban ngày lúc 05:00 và ban đêm lúc 18:00 theo giờ địa phương. Khi đang chờ đồng bộ giờ, thiết bị dùng giao diện tối. Cả hai chế độ dùng mức sáng đã lưu.

[Bản demo thiết kế, 71 màn hình và trạng thái](nhat-quy/index.html)

**Bedroom options** chia thanh trượt và chế độ cài sẵn thành hai màn hình nối bằng nút **Presets** và **Adjust**. **Print details** có ba tab **Metrics**, **Job** và **Status**, với nút hủy lệnh in ở hàng cuối. Weather, Wi-Fi, Firmware update và hộp thoại dùng bố cục cố định.
