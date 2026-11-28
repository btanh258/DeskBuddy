# Đo hiệu năng trên CYD

Build cấu hình có đo đạc bằng `pio run -e desk-buddy-cyd-profile`. Khi board CYD kết nối USB, nạp cấu hình này bằng `pio run -e desk-buddy-cyd-profile -t upload` và mở serial ở 115200 baud. Hai bản build mặc định dùng bản phát hành.

| Log | Ý nghĩa |
| --- | --- |
| `ui_tick` | Thời gian xử lý một vòng LVGL, gồm dữ liệu gửi ra panel |
| `ui_event_to_flush` | Từ khi LVGL phát sự kiện thao tác đến khi hoàn tất lần gửi pixel đầu tiên trong vòng 500 ms |
| `command_wait` | Từ khi xếp lệnh đến lúc tác vụ LAN nhận lệnh |
| `command_run` | Thời gian xử lý lệnh, gồm lần xác minh máy in nếu có |
| `heap_min`, `heap_largest`, `*_stack_free` | Heap nhỏ nhất, khối cấp phát liên tục lớn nhất còn trống và dung lượng stack thấp nhất còn dư |

`p95_upper_us` là cận trên theo nhóm mẫu trong 10 giây, tính bằng micro giây. `ui_event_to_flush` ghi các thao tác có lần gửi pixel trong cửa sổ 500 ms, nên chỉ diễn giải cùng số mẫu và số thao tác thực hiện. Thời gian này bắt đầu sau khi trình điều khiển đã đọc chạm. Tác vụ TLS in mức stack tối thiểu còn dư sau mỗi lượt tải thời tiết hoặc AQI.

Đo trong ba tình huống. Giữ giao diện Printer hoặc Lights trên CYD, lặp lại thao tác vuốt và thao tác tương tác phù hợp, rồi so sánh độ trễ và heap giữa các lượt.

1. Mạng và Moonraker hoạt động bình thường.
2. Moonraker tạm thời không phản hồi. Thử thao tác giao diện và Tuya.
3. Tải thời tiết khi điều khiển LAN. Dùng log `weather` hoặc `aqi` để đối chiếu thời điểm tải.

Khi đo trên máy in thật, ưu tiên kiểm tra trạng thái và tương tác UI. Dùng một lệnh in thử riêng để kiểm tra Cancel.

Điều khiển LAN được ưu tiên trước thăm dò nền khi hàng đợi có lệnh. Yêu cầu LAN đã gửi tiếp tục chạy đến phản hồi hoặc timeout. HTTPS thời tiết và AQI chạy trong một tác vụ độc lập. Các lượt đọc lịch sử, metadata và đuôi G-code của máy in được lên lịch riêng.
