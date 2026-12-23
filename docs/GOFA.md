# GOFA HUD trên DeskBuddy 2.7.0

Vào **Settings → Update → Check update** để tìm bản mới. Nếu máy dùng 2.6.5 và không truy cập được GitHub, tải `firmware.bin` từ [bản 2.7.0](https://github.com/btanh258/DeskBuddy/releases/tag/v2.7.0), mở **Open web OTA** rồi gửi tệp từ máy cùng mạng. Giữ nguồn ổn định đến lúc khởi động lại. OTA chỉ nhận phiên bản cao hơn bản đã cài. Đóng Web OTA và quay về Home để tiếp tục điều khiển Nest Mini.

[Mở demo ngoại tuyến](gofa-demo.html) để xem các trạng thái HUD và nghe mẫu B. MAC và dữ liệu trong demo đều là ví dụ.

## Kết nối điện thoại

1. Đăng ký MAC Bluetooth của bo theo [hướng dẫn GOFA](https://hud.platform.gofa.vn/docs#2-ket-noi-hud-voi-ung-dung-gofa). Chờ duyệt.
2. Giữ Home để vào HUD. Máy chờ tác vụ mạng kết thúc rồi khởi động lại một lần để dành bộ nhớ cho BLE. Máy tự đóng cửa sổ Web OTA đang chờ. Đợi cập nhật hoàn tất và đóng trang cấu hình trước khi thử.
3. Khi xe đang đỗ, quét HUD từ ứng dụng GOFA và chọn **HUD_DeskBuddy**. Kiểm tra kết nối, tốc độ, biển báo và khả năng kết nối lại.
4. Bấm **Thoát** để dừng cảnh báo, tắt BLE và quay lại Home. Wi-Fi sẽ kết nối lại. Ở chế độ DeskBuddy, bộ nhớ bộ điều khiển Bluetooth được trả lại cho hệ thống để phục vụ HTTPS, bao gồm thời tiết, AQI và OTA.

Bản thử ghép tiền tố `00002a60-0000-1000-8000` theo [cấu hình GOFA của Kamoji](https://docs.kamoji.bot/docs/apps/examples/#gofa-hud) với MAC Bluetooth của từng bo. Có thể thay GOFA_UUID_PREFIX trong include/gofa.local.h để thử cục bộ. Các số trường Protobuf trong src/gofa_wire.h và đơn vị tốc độ vẫn là giả định. Cần đối chiếu với app thật trước khi tin vào dữ liệu hoặc cảnh báo. Nếu gói không được hỗ trợ, xem log USB để biết mã đặc tính, độ dài và byte khóa.

## Đọc MAC qua USB trên Windows

1. Cắm DeskBuddy bằng cáp USB dữ liệu, mở Device Manager → Ports (COM & LPT). Xác định cổng USB mới xuất hiện. Bỏ qua cổng có chữ “Standard Serial over Bluetooth link”.
2. Đóng Serial Monitor. Trong thư mục dự án thử nghiệm, chạy lệnh bên dưới, thay COM7 bằng cổng vừa tìm. Lệnh sẽ khởi động lại bo và đọc MAC gốc, không ghi flash.

```powershell
python tools/gofa_mac.py COM7
```

3. Công cụ tính MAC Bluetooth dự kiến cho ESP32 đời gốc với bốn MAC mặc định. Khi có bản thử được duyệt, đối chiếu với địa chỉ Bluetooth thực của bo, ưu tiên địa chỉ hiện trên HUD khi quảng bá BLE. Không đăng ký MAC mẫu, Wi-Fi hoặc điện thoại. [Cách Espressif gán địa chỉ](https://docs.espressif.com/projects/esp-idf/en/latest/esp32/api-reference/system/misc_system_api.html) và [lệnh đọc MAC](https://docs.espressif.com/projects/esptool/en/latest/esp32/esptool/basic-commands.html).
4. Từ [GOFA HUD Platform](https://hud.platform.gofa.vn/docs), chọn **Vào trang đăng ký thiết bị** → **Đăng nhập với Google** → nhập **MAC address** → **Đăng ký MAC**. Chờ thông báo thành công. Nếu không thấy liên kết hoặc quyền đăng ký, hỏi bộ phận hỗ trợ.
5. Khi đã có cấu hình và firmware tương thích, quét HUD trong ứng dụng GOFA, chọn HUD_DeskBuddy. Kiểm tra dữ liệu khi xe đang đỗ, thử ngắt và nối lại. Chưa có xác nhận từ GOFA về phí hay quyền cho cá nhân.

## Cảnh báo quá tốc độ

Khi không có mẫu tốc độ mới trong 5 giây, HUD hiện **Chờ tốc độ**, ẩn các số cũ và dừng cảnh báo. Giữ nguyên kết nối BLE để nhận lại dữ liệu tự động. Nếu mất kết nối, HUD quảng bá lại ngay và kiểm tra mỗi 2 giây trong lúc chờ điện thoại. Ứng dụng trên điện thoại quyết định việc kết nối lại. Khi đã đỗ xe, có thể dùng **Kết nối lại** để ngắt phiên hiện tại rồi chọn HUD trong ứng dụng nếu cần.

[Nghe mẫu B ở mức 100%](gofa-alert-B-rapid.wav). Hai tiếng bíp 1.047 Hz, mỗi tiếng dài 90 ms, cách nhau 85 ms. Sau 135 ms nghỉ, cụm tiếp theo bắt đầu. Mỗi chu kỳ dài 400 ms. Tệp mẫu có tám chu kỳ. Thiết bị tự tổng hợp âm bằng bộ phát sẵn có, không đọc WAV từ thẻ nhớ.

- Khi đã biết giới hạn, HUD so sánh tốc độ mới nhất với giới hạn đó. Ví dụ, 61 km/h ở đoạn cho phép 60 sẽ phát ngay. Về 60 hoặc thấp hơn sẽ gửi lệnh ngắt ở vòng xử lý giao diện tiếp theo. Nếu chưa có giới hạn, HUD chỉ dựa vào cờ quá tốc độ mới nhận từ GOFA, kèm tốc độ hợp lệ.
- Dừng khi thoát, mất kết nối, tốc độ ngừng cập nhật 5 giây hoặc GOFA gửi trạng thái mute. Giữ chế độ tắt tiếng toàn máy. Khi có âm thanh, riêng mẫu B dùng mức tối đa, không ghi lại cài đặt âm lượng. Nhắc thuốc và báo thức vẫn được ưu tiên.
- Các giá trị và thời hạn trên dành cho bản thử. Cần đối chiếu nhịp gửi, mã biển báo và quy ước mute bằng gói tin đã xác nhận. Độ trễ thực còn phụ thuộc điện thoại, BLE và bộ đệm loa.

## Build và kiểm tra

Sau khi thử HUD và bấm Thoát, `rx` cho biết số bản tin tổng cộng và số bản tin tốc độ đọc được. `idle` là số giây từ bản tin cuối và từ tốc độ cuối đến lúc thoát. Chỉ lưu số đếm trong RAM.

Trên CYD, LVGL dùng vùng riêng 26 KiB. Trang vượt mức này dùng thêm heap của ESP-IDF và trả lại khi giải phóng đối tượng. Mục đích là tăng RAM trống cho TLS khi ở Home. Để kiểm tra sau khi thoát HUD, đọc trường `ble` dạng hex trong header bên dưới. Bit 0, 1, 2, 3, 8, 9 ứng với gói đã giải mã trên 3030, 3031, 3032, 3033, 3038, 3039. Các bit tương ứng cộng thêm 16 biểu thị có gói bị từ chối. Cờ tự xóa khi khởi động lại.

Trong 5 phút người dùng mở Web OTA, phản hồi GET / trên mạng nội bộ có header `X-DeskBuddy-Health`. Bộ số `w` và `a` lần lượt ghi HTTP, lỗi TLS, lỗi JSON, heap trống và khối lớn nhất trước yêu cầu. `ok` cho biết dự báo và AQI còn hạn, `gh` ghi HTTP, lỗi TLS và lỗi JSON của Check update. `fail` là số byte của lần cấp phát thất bại gần nhất. `hud` bằng 1 nếu BLE đã chạy, -4 khi tác vụ mạng từ chối và -5 nếu BLE không khởi động được. Không ghi thông tin Wi-Fi, địa chỉ thiết bị, vị trí hoặc nội dung dẫn đường vào header.

Dùng môi trường desk-buddy-gofa-test trong platformio.gofa.ini cho CYD JC2432W328C. Không cần thẻ nhớ. Môi trường desk-buddy-gofa-panel chỉ dùng để thử riêng màn hình và BLE. Không dùng nó để thay firmware DeskBuddy.

Chạy tests/host/gofa_tones.cpp, tests/host/policies.cpp, các bài thử Python và tools/gofa_check.py trước khi ký. Mỗi ô OTA chứa tối đa 1.966.080 byte gồm 134 byte chữ ký và thông tin đi kèm. Kiểm tra lại dung lượng sau mỗi lần build. Trên bo thật cần thử thời tiết, AQI, Check update trước và sau khi vào HUD, ngắt BLE giữa cảnh báo, kiểm tra báo thức và theo dõi heap.
