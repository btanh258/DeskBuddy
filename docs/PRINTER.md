# Máy in 3D Klipper và Moonraker trên SPARKX i7

[DeskBuddy](../README.md) · [Cấu hình thiết bị](SETUP.md#mạng-và-dữ-liệu) · [Kiểm tra trên CYD](CHECKLIST.md)

Đặt host và cổng trong **DeskBuddy devices** sau khi mở cổng Wi-Fi setup. Nếu Moonraker yêu cầu xác thực, chọn **HTTPS**, nhập hostname của reverse proxy và API key. Với CA nội bộ, dán PEM của CA. DeskBuddy xác minh chứng thư, gửi `X-Api-Key` qua HTTPS và hiển thị lỗi xác thực cho phản hồi 401/403. HTTPS cần đồng hồ đã đồng bộ. Có thể dùng HTTP với Moonraker trên mạng tin cậy và giới hạn dải IP được phép truy cập. [Cấu hình Moonraker](https://moonraker.readthedocs.io/en/latest/configuration/#authorization)

Để cài sẵn lúc build, dùng `PRINTER_HOST`, `PRINTER_PORT`, `PRINTER_TLS`, `PRINTER_API_KEY` và `PRINTER_CA_CERT` trong `include/config.h`. Khi host trống, máy in ở trạng thái chưa cấu hình.

- Khi mở tab Máy in 3D hoặc bật sáng màn ở tab này, DeskBuddy đọc lại ổ i7.
  Nếu i7 xác nhận tắt, hộp thoại cho chọn **Giữ tắt** hoặc **Bật máy in**.
  Giữ tắt ngừng truy vấn máy in. DeskBuddy tiếp tục kiểm tra i7 theo lịch
  của ổ và đọc lại ngay khi trở vào tab. Bật máy in gửi lệnh bật i7 rồi
  đọc lại nguồn. Nếu ổ chưa phản hồi, tab chờ mẫu nguồn mới trước khi đọc máy in.
- Khi i7 đã xác nhận bật, DeskBuddy tiếp tục theo dõi máy in ở các tab và
  khi màn tối. i7 được đọc mỗi 10 giây ngoài tab Thiết bị trong phiên in,
  kể cả tạm dừng. Khi mất trạng thái phiên liên tục, sau 2 phút nhịp đo giảm
  xuống một lần mỗi phút, sau 10 phút là mỗi 5 phút và sau một giờ là mỗi giờ.
  Khi xác nhận đang in trở lại, nhịp nhanh được khôi phục. Sau phiên, ổ trở về lịch nền một giờ. Khi đã xác nhận
  i7 tắt, DeskBuddy dừng đọc Moonraker. Bản chưa ghép i7 vẫn dùng được
  Moonraker độc lập.
- Mất mẫu hoặc Wi-Fi ngắn hạn hiện trạng thái kết nối lại ngay trên tab.
  Sau 15 giây liên tục chưa có mẫu mới, tab báo ngoại tuyến. Lỗi kết nối
  không bật đèn nền. Cảnh báo lỗi in và hoàn tất có cơ chế riêng.
- Khi màn tối, i7 đã xác nhận bật và máy in rảnh, đầu in và bàn đều nguội (tối đa 40°C, hai nhiệt độ đặt bằng 0), DeskBuddy hỏi Moonraker khoảng 30 giây/lần. Trong 30 giây cuối trước mốc nhắc tắt nguồn và khi lời nhắc còn chờ, nhịp đọc trở về 10 giây. Nếu máy rảnh nhưng còn nóng hoặc thiếu số đo, nhịp vẫn là 10 giây. Bật sáng màn yêu cầu đọc mới. Lệnh cắt điện luôn đọc lại máy in.
- Khi máy đang in hoặc màn đang sáng, firmware ưu tiên truy vấn Moonraker khoảng 5 giây một lần. Khi truy vấn thất bại hoặc dữ liệu đã đủ 15 giây, trang máy in ẩn số liệu cũ và báo trạng thái kết nối. Công suất ổ cắm có thời hạn riêng là 20 giây. Tên file, tiến độ, lớp, thời gian in và lượng nhựa chỉ hiện khi máy xác nhận đang in hoặc tạm dừng.
- Tiến độ lấy từ `display_status.progress` hoặc `virtual_sdcard.progress`. Nếu SPARKX không điền trường lớp của Klipper, firmware đọc `virtual_sdcard.layer` và `layer_count`. Nếu không có đối tượng `fan`, firmware đọc tốc độ đặt của quạt làm mát mẫu in từ `output_pin fan0`.
- **Time left** trên trang Printer hiển thị thời gian còn lại nếu có ước tính. Khi cần hai dòng, số giờ và phút nằm cùng một dòng. Trang **Details** hiển thị tên file, thời gian đã in, công suất, nhiệt độ, quạt, trục Z, lượng nhựa và giờ dự kiến trên một màn hình. Nút **Cancel print** nằm phía dưới. **ETA** là giờ hoàn thành dự kiến theo đồng hồ địa phương, dựa trên thời lượng slicer hoặc tiến độ hiện tại. **Filament** là số gram slicer ước tính cho toàn bộ lệnh in. Firmware đọc metadata của Moonraker hoặc phần cuối G-code nếu metadata thiếu giá trị. Khi một nguồn đã đọc xong, DeskBuddy giữ kết quả cho tệp đang in, kể cả khi thiếu trường. Lỗi truyền dữ liệu được thử lại với khoảng chờ tăng dần đến 5 phút. Nếu slicer chỉ ghi tổng lượng nhựa, số này có thể gồm cả nhựa xả và tháp lau đầu in.
- **Pause** và **Cancel** yêu cầu chạm lần hai trong 5 giây. Firmware kiểm tra phiên in trước khi gửi lệnh. Khi chưa có Job ID, các lần tìm tự động cách nhau 30 giây, 1 phút, 2 phút, 4 phút rồi 5 phút. Vào trang điều khiển sẽ ưu tiên tìm lại. Trước khi ngủ, một lệnh vừa được máy in chấp nhận được dành tối đa một lượt đọc trạng thái ngắn để xác minh. **Cancel** cần thêm Job ID đang hoạt động từ lịch sử Moonraker. **Resume** cần Job ID và chỉ gửi lệnh khi DeskBuddy đọc lại thấy đúng lượt in vẫn đang tạm dừng. [Moonraker Print Job Management](https://moonraker.readthedocs.io/en/latest/external_api/printer/#print-job-management)
- Lệnh ổ cắm hết hạn sau 5 giây. Nếu bấm tắt trên lời nhắc lúc HTTPS đang bận,
  DeskBuddy đợi trong thời hạn của lệnh. Nếu hết hạn, lời nhắc có thể xuất hiện lại
  ngay khi vẫn đủ điều kiện để người dùng xác nhận lại. Sau khi chạm xác nhận, DeskBuddy đọc lại Moonraker. Cả tắt thủ công lẫn lời nhắc sau 30 phút rảnh đều cần máy rảnh, hai nhiệt độ đặt bằng 0 và nhiệt độ đo được của đầu in và bàn trong khoảng 0–40°C. Khi mất kết nối, dữ liệu thiếu hoặc máy đang in hay tạm dừng, ổ cắm giữ điện. Nhấn giữ thẻ **Plug i7** trong **Devices** để xem lý do và nhiệt độ.
- Khi in hoàn tất, DeskBuddy phát ba nốt đi lên và hiện nút **OK** màu xanh lá. Khi máy in báo lỗi, cụm ba nốt cao–thấp–thấp có khoảng nghỉ 4 giây giữa các lượt. Chạm **Stop** để tắt âm. Trạng thái **Wiping** xuất hiện khi nội dung Moonraker gửi về cho biết đầu in đang được lau. Để xem công suất, hãy cấu hình ổ cắm Tuya có hỗ trợ đo điện.

Với máy Creality dùng Moonraker trong mạng LAN và có biến chuẩn bị của macro START_PRINT, DeskBuddy đọc thêm trạng thái trên WebSocket cổng 9999. Khi máy rảnh ổn định, kênh phụ này được đọc khoảng một phút một lần. Khi đổi giai đoạn, cần xác minh lỗi hoặc xác nhận cắt điện, máy kiểm tra lại. Bước 15 hiển thị **Kiểm tra bàn in**. Nếu chỉ xác nhận được máy đang chuẩn bị, màn hình hiển thị **Đang chuẩn bị**. Khi cấu hình Moonraker qua HTTPS, thiết bị chỉ dùng kết nối đã cấu hình.

DeskBuddy ghi nhớ theo địa chỉ máy in nếu kênh Creality LAN đã từng trả trạng thái hợp lệ. Khi người dùng xác nhận cắt điện, nếu kênh đó không trả lời và máy đang dùng LAN, ổ i7 giữ điện. Máy chỉ dùng Moonraker hoặc HTTPS tiếp tục theo các điều kiện rảnh và nguội.

Thông điệp trạng thái thường mới nhất hiện trên màn chính của tab **Máy in 3D** khi có kết nối. Thông điệp này không đánh thức màn đang tối. Lỗi in xếp sau lời nhắc thuốc chỉ bắt đầu tính thời lượng chuông khi hiện ra, nếu trạng thái lỗi còn mới và đang ngoài giờ yên lặng. Lỗi đã hết trong khi chờ được bỏ qua.
