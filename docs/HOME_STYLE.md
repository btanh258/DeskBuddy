# Giao diện 320 × 240

Từ [Trang chủ](../README.md#dùng-tại-bàn), chạm số giờ để mở Hẹn giờ hoặc giữ biểu tượng ngôi nhà ở thanh dưới để vào [GOFA HUD](GOFA.md). Khi HUD hoạt động, máy dành kết nối cho Bluetooth. Bấm **Thoát** để về Trang chủ và kết nối lại Wi-Fi. Đóng Web OTA trước khi kiểm tra điều khiển Nest Mini.

Khi màn sáng ở Trang chủ hoặc trang dự báo, thời tiết cập nhật mỗi 15 phút và AQI ngoài trời mỗi 30 phút. Khi trở lại trang, dữ liệu còn hạn hiện ngay và từng mục đến hạn sẽ được tải lại. Trong màn điều khiển Nest Mini, hai lượt tải này chờ đến khi thoát màn điều khiển. Khi mở Hẹn giờ, chuyển sang tab khác hoặc tắt màn, DeskBuddy dừng lên lịch tải thời tiết, AQI và ngắt kết nối điều khiển loa. Loa tiếp tục phát nhạc độc lập. Khi dùng máy in qua HTTPS, DeskBuddy giữ kết nối Nest nếu bộ nhớ còn đủ cho hai kết nối. Khi bộ nhớ thấp, thiết bị nhường bộ nhớ cho máy in và đọc lại trạng thái nhạc.

[Trang chủ với thanh điều hướng ở chế độ sáng và tối](navigation-day-night.png) · [Bản mô phỏng tương tác của giao diện cũ](dark-theme/index.html)

Trong **Settings → Display & sound**, bấm nút chế độ để chuyển lần lượt **Theme Auto → Day Mode → Night Mode → Theme Auto**. Chọn **Day Mode** để dùng nền kem, chữ nâu và điểm nhấn xanh lá, hoặc **Night Mode** để dùng nền tím than với điểm nhấn hổ phách. DeskBuddy lưu lựa chọn trên thiết bị. **Theme Auto** theo giờ địa phương, chuyển sang ngày lúc 05:00 và sang đêm lúc 18:00, cùng mốc với icon thời tiết. Auto dùng giao diện đêm khi đang chờ đồng bộ giờ. Cả hai chế độ dùng độ sáng đã chọn trong **Display & sound** (10–100%). Tiếng chạm ở cả hai giao diện theo nút Sound On/Mute. Báo thức và lời nhắc theo cài đặt âm thanh của chúng.

Các nút điều hướng dùng ký hiệu LVGL của bản kem. Biểu tượng thiết bị và ứng dụng dùng lại các hình khối tô màu của bộ cũ. Thanh tab dưới cùng dùng năm biểu tượng của menu gốc. Tab đang mở có biểu tượng trắng trên nền bo góc, màu xanh lá đậm ban ngày và nâu hổ phách ban đêm. Chạm một tab hoặc vuốt ngang để đổi trang.

Home đặt đồng hồ và ngày ở thẻ trái, nhiệt độ, tình trạng thời tiết và AQI ở thẻ phải. Chạm thẻ đồng hồ để mở **Hẹn giờ**. Chạm thẻ thời tiết để mở **Weather** với icon mặt trời và mây ở tiêu đề. Weather hiển thị vị trí, tình trạng, nhiệt độ, cảm giác thực, khả năng mưa, độ ẩm và gió. Thẻ **24 hours** tóm tắt nhiệt độ và lượng mưa tại ba mốc, còn thẻ **7 days** hiển thị biểu tượng thời tiết của hôm nay và hai ngày kế tiếp. Chạm từng thẻ để xem dự báo đầy đủ. Icon theo tình trạng thời tiết trên Home, Weather và Forecast dùng bộ ngày từ 05:00 đến 17:59 và bộ đêm từ 18:00 đến 04:59 theo giờ địa phương.

Khi Google Nest Mini trên cùng mạng báo đang phát qua Google Cast, phía trên số giờ xuất hiện nốt nhạc và tên bài hát hoặc video. Tiêu đề dài tự cuộn ngang. Nếu ứng dụng chưa gửi tiêu đề, nút hiển thị **Đang phát**. Chạm nút để xem tên bài và nghệ sĩ, phát tiếp hoặc tạm dừng, đổi bài và chỉnh âm lượng từng 5 điểm phần trăm. Các nút chuyển bài phụ thuộc vào khả năng ứng dụng đang phát. Khi tạm dừng, Trang chủ giữ tên bài và đổi nốt nhạc thành biểu tượng tạm dừng. Chạm vào chỉ báo để mở điều khiển và phát tiếp. Khi loa nghỉ hoặc trạng thái hết hạn, vùng phía trên giờ để trống. Chạm số giờ vẫn mở **Hẹn giờ**. [Xem demo Nest Mini ở chế độ sáng](nest-mini-preview.png)

Âm lịch Việt Nam nằm dưới ngày dương và dùng cùng màu chữ, có đánh dấu tháng nhuận. Firmware tính ngày âm từ bảng sóc và trung khí theo UTC+7 cho các ngày dương trong giai đoạn 2000–2099. Dữ liệu được lập từ thiên lịch [JPL DE440](https://ssd.jpl.nasa.gov/doc/de440_de441.html) theo [quy tắc lịch Việt Nam](https://honguyenviet.com/amlich/calrules.html), nên mục này chỉ cần đồng hồ đúng ngày.

Hai tab Forecast dùng khung cùng kích thước và icon lịch thời tiết. Tab **24 hours** có tám mốc cách nhau ba giờ, dùng hổ phách cho nhiệt độ và xanh dương cho lượng mưa. Tab **7 days** căn giữa biểu tượng thời tiết trong từng cột ngày. Details của máy in dùng icon tài liệu và kính lúp, Medicine dùng icon viên nang.

Timer đặt đếm ngược, bấm giờ và báo thức trong ba tab. Devices xếp bốn thiết bị Tuya thành hai hàng và dành hàng cuối cho máy lọc. Chạm thẻ để bật/tắt thiết bị hoặc nhấn giữ để xem tùy chọn. 3D Printer đặt tiến độ và các thao tác in trên cùng màn hình. Work nhóm phiên làm việc, nước và các lối tắt nhắc nhở. Settings xếp sáu mục thành hai cột. Hộp thoại dùng chung bố cục, với viền cùng màu icon để nhận biết loại thông báo.

**Bedroom options** chia thanh trượt và chế độ cài sẵn thành hai màn hình nối bằng nút **Presets** và **Adjust**. **Print details** hiển thị tên file, thời gian, công suất và các thông số trên một màn hình. Nút hủy lệnh in nằm phía dưới. Weather, Wi-Fi, Firmware update và hộp thoại dùng bố cục cố định.

## Thao tác nhanh

- **Hẹn giờ** có nút cộng nhanh 10 giây, 1 phút, 5 phút hoặc 10 phút. Tạm dừng giữ nguyên thời gian còn lại. Sau khi hủy, có 5 giây để hoàn tác. Hai báo thức lưu trên thiết bị và có thể báo mốc đã lỡ khi đồng bộ giờ muộn.
- **Thiết bị** hiển thị trạng thái kết nối bể cạn và bể cá, công suất và dòng điện của ổ i7. Khi đã cấu hình máy lọc, nhấn giữ để xem PM2.5, chế độ, nhiệt độ, độ ẩm và tuổi thọ lõi lọc.
- **Máy in 3D** ẩn dữ liệu Moonraker sau 15 giây và công suất ổ cắm sau 20 giây nếu thiếu mẫu mới. Sau 30 phút rảnh và khi máy đã nguội, DeskBuddy có thể nhắc tắt nguồn. [Điều kiện tắt nguồn](PRINTER.md)
