# Đo hiệu năng trên CYD

Build cấu hình có đo đạc bằng `pio run -e desk-buddy-cyd-profile`. Khi board CYD kết nối USB, nạp cấu hình này bằng `pio run -e desk-buddy-cyd-profile -t upload` và mở serial ở 115200 baud. Cấu hình đo này dựa trên bản CYD cơ bản. Khi cần đo BLE, dùng đúng cấu hình có GOFA và thử trên bo thật.

| Log | Ý nghĩa |
| --- | --- |
| `ui_tick` | Thời gian xử lý một vòng LVGL, gồm dữ liệu gửi ra panel |
| `ui_event_to_flush` | Từ khi LVGL phát sự kiện thao tác đến khi hoàn tất lần gửi pixel đầu tiên, kể cả mẫu vượt 500 ms |
| `command_wait` | Từ khi xếp lệnh đến lúc tác vụ LAN nhận lệnh |
| `command_run` | Thời gian xử lý lệnh, gồm lần xác minh máy in nếu có |
| `heap_min`, `heap_largest`, `*_stack_free` | Heap nhỏ nhất, khối cấp phát liên tục lớn nhất còn trống và dung lượng stack thấp nhất còn dư |

`p95_upper_us` là cận trên theo nhóm mẫu trong 10 giây, tính bằng micro giây. `ui_event_to_flush` tính từ sự kiện đầu tiên còn chờ. Log `flush_over_500ms` đếm mẫu vượt ngưỡng, `merged_inputs` đếm sự kiện bổ sung trước lần gửi đó và `pending_ms` cho biết thời gian chờ khi chưa có lần gửi tiếp theo. Thời gian này bắt đầu sau khi trình điều khiển đã đọc chạm. Tác vụ TLS in mức stack tối thiểu còn dư sau mỗi lượt tải thời tiết hoặc AQI.

Đo trong ba tình huống. Giữ giao diện Printer hoặc Lights trên CYD, lặp lại thao tác vuốt và thao tác tương tác phù hợp, rồi so sánh độ trễ và heap giữa các lượt.

1. Mạng và Moonraker hoạt động bình thường.
2. Moonraker tạm thời không phản hồi. Thử thao tác giao diện và Tuya.
3. Tải thời tiết khi điều khiển LAN. Dùng log `weather` hoặc `aqi` để đối chiếu thời điểm tải.

Khi đo trên máy in thật, ưu tiên kiểm tra trạng thái và tương tác UI. Dùng một lệnh in thử riêng để kiểm tra Cancel.

Điều khiển LAN được ưu tiên trước thăm dò nền khi hàng đợi có lệnh. Yêu cầu LAN đã gửi tiếp tục chạy đến phản hồi hoặc timeout. HTTPS thời tiết và AQI chạy trong một tác vụ độc lập. Các lượt đọc lịch sử, metadata và đuôi G-code của máy in được lên lịch riêng.

CI Build ghi dung lượng binary CYD và số byte còn lại trong slot OTA nhỏ nhất vào phần tổng kết. Khi có phiên bản cơ sở, CI build phiên bản đó với cùng khóa thử nghiệm để báo chênh lệch dung lượng.

**Dung lượng bản có GOFA** được đo riêng trong [Release](RUNNER.md#phát-hành). Bản build cục bộ 2.8.3 dự kiến chiếm 1.961.830 trong 1.966.080 byte mỗi phân vùng OTA, gồm 134 byte chữ ký và thông tin đi kèm, còn 4.250 byte. Bản có GOFA ghi mã lỗi TLS dạng thập phân và hex trên Serial để tiết kiệm flash cho AOD. Việc kiểm tra chứng chỉ và chữ ký OTA giữ nguyên. Kiểm tra lại từng bản build vì tùy chọn biên dịch và cấu hình riêng có thể thay đổi kích thước.

Khi kiểm tra bộ nhớ, thử lại thời tiết, AQI và GitHub OTA trước và sau một phiên HUD. Đọc [chẩn đoán qua Wi-Fi](GOFA.md#chẩn-đoán-qua-wi-fi) sau khi chạy thử. Đóng Web OTA trước khi đo lại kết nối Nest Mini.
