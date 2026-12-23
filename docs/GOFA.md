# GOFA HUD trên DeskBuddy

[DeskBuddy](../README.md) · [Cài đặt và cập nhật](SETUP.md#cập-nhật) · [Demo bản 2.7.2](https://github.com/btanh258/DeskBuddy/releases/download/v2.7.2/gofa-demo.html) · [Nghe cảnh báo](gofa-alert-B-rapid.wav)

GOFA trên điện thoại gửi dữ liệu qua Bluetooth LE. DeskBuddy chuyển giữa chế độ để bàn dùng Wi-Fi và chế độ HUD. Không cần thẻ nhớ. Dữ liệu và MAC trong ảnh, demo đều là ví dụ. Tải tệp HTML và mở bằng trình duyệt để thử các trạng thái ngoại tuyến.

## Giao diện sáng và tối

Từ 2.7.1, GOFA dùng chung màu nền, màu thẻ và lựa chọn giao diện của DeskBuddy. Trước khi mở HUD, vào **Cài đặt → Cá nhân hóa** rồi chọn **Giao diện sáng**, **Giao diện tối** hoặc **Giao diện tự động**. Chế độ tự động dùng nền kem từ 05:00 đến trước 18:00 theo giờ thiết bị và nền tối vào các giờ còn lại hoặc khi chưa có giờ hợp lệ.

![Hàng trên là giao diện sáng, hàng dưới là giao diện tối. Địa chỉ Bluetooth và dữ liệu dẫn đường đều là ví dụ.](gofa-themes.png)

Trong [demo tương tác](gofa-demo.html), bấm **Sáng** hoặc **Tối** để so sánh cùng một tình huống. Từ bản 2.7.2, HUD tăng cỡ chữ đơn vị, giới hạn và tên đường. Hai hàng cảnh báo tự chia chỗ cho tên biển báo và khoảng cách, ưu tiên cỡ chữ 16 px và thu về 14 px khi cần. Khi khởi động lại để vào HUD, màn hình có thể đảo màu trong chốc lát. Các tùy chọn độ sáng và chế độ ngủ vẫn áp dụng như trước.

## Kết nối điện thoại

1. Khi xe đang đỗ, hoàn tất cập nhật nếu có, đóng cổng cấu hình Wi-Fi và giữ biểu tượng **Trang chủ**. Máy chờ tác vụ mạng kết thúc, đóng Web OTA đang chờ rồi khởi động lại một lần để dành bộ nhớ cho Bluetooth.
2. Ghi lại **Bluetooth MAC** trên màn hình chờ. Dùng địa chỉ của chính bo trong [cổng GOFA HUD](https://hud.platform.gofa.vn/docs#2-ket-noi-hud-voi-ung-dung-gofa), đăng nhập và đăng ký MAC. Dùng địa chỉ Bluetooth, tránh nhập nhầm MAC Wi-Fi hoặc MAC ví dụ. Nếu thiết bị đã được duyệt, chuyển sang bước tiếp theo.
3. Mở ứng dụng GOFA trên điện thoại, quét HUD và chọn **HUD_DeskBuddy**. Kiểm tra dữ liệu khi xe đang đỗ.
4. Bấm **Thoát** để dừng cảnh báo, tắt Bluetooth và quay lại Trang chủ. Wi-Fi sẽ kết nối lại.

## Đọc trạng thái HUD

| Hiển thị | Ý nghĩa và cách xử lý |
| --- | --- |
| Chờ kết nối | HUD đang phát tín hiệu Bluetooth. Kiểm tra MAC đã được duyệt rồi tìm thiết bị trong GOFA. |
| Tốc độ hoặc giới hạn hiện `--` | Chưa có giá trị hợp lệ. Dấu gạch không có nghĩa là tốc độ bằng 0. |
| Hai hàng dưới trống | Ứng dụng chưa gửi biển báo hoặc camera phía trước mà HUD nhận diện được. Vẫn có thể nhận tốc độ bình thường. |
| Chưa dẫn đường | Chưa có tuyến đang dẫn. Khi có dữ liệu, HUD hiển thị hướng rẽ, khoảng cách và tên đường. |
| Chờ tốc độ | Bluetooth vẫn kết nối. Sau 5 giây thiếu tốc độ mới, HUD ẩn số cũ và dừng âm báo. Khi nhận lại dữ liệu, HUD tự cập nhật. |
| Mất kết nối | HUD tự phát tín hiệu lại và kiểm tra mỗi 2 giây. Việc tự nối lại phụ thuộc ứng dụng điện thoại. |
| Mạng bận | Đợi máy hoàn tất khởi động và tác vụ mạng. Đóng cổng cấu hình và xử lý hộp thoại còn mở rồi thử lại. |

Chỉ dùng **Kết nối lại** khi đã đỗ xe và dữ liệu vẫn chưa trở về. Nút này ngắt phiên hiện tại để có thể chọn lại HUD trong ứng dụng.

HUD còn thử nghiệm. Đã thử kết nối GOFA và nhận bản tin trên CYD. Độ chính xác của từng loại biển báo, đơn vị và độ trễ vẫn cần đối chiếu với dữ liệu thực. Luôn theo dõi đồng hồ xe và biển báo trên đường. Điều kiện sử dụng và phí dịch vụ do GOFA quy định.

## Đọc MAC qua USB trên Windows

Nếu chưa vào được màn hình chờ, cắm cáp dữ liệu, xác định cổng trong **Device Manager → Ports (COM & LPT)** và đóng Serial Monitor. Thay `COM7` bằng cổng của bo. Lệnh sau khởi động lại bo để đọc MAC gốc.

```powershell
python tools/gofa_mac.py COM7
```

Công cụ tính MAC Bluetooth dự kiến cho ESP32 đời gốc với bốn MAC mặc định. Ưu tiên địa chỉ Bluetooth hiện trực tiếp trên màn hình chờ. [Cách Espressif gán địa chỉ](https://docs.espressif.com/projects/esp-idf/en/latest/esp32/api-reference/system/misc_system_api.html)

## Cảnh báo quá tốc độ

[Nghe mẫu B ở mức 100%](gofa-alert-B-rapid.wav). Hai tiếng bíp 1.047 Hz, mỗi tiếng dài 90 ms, cách nhau 85 ms. Sau 135 ms nghỉ, cụm tiếp theo bắt đầu. Mỗi chu kỳ dài 400 ms. Tệp mẫu có tám chu kỳ. Thiết bị tự tổng hợp âm bằng bộ phát sẵn có, không đọc WAV từ thẻ nhớ.

- Khi đã biết giới hạn, HUD so sánh tốc độ mới nhất với giới hạn đó. Ví dụ, 61 km/h ở đoạn cho phép 60 sẽ phát ngay. Về 60 hoặc thấp hơn sẽ gửi lệnh ngắt ở vòng xử lý giao diện tiếp theo. Nếu chưa có giới hạn, HUD chỉ dựa vào cờ quá tốc độ mới nhận từ GOFA, kèm tốc độ hợp lệ.
- Dừng khi thoát, mất kết nối, tốc độ ngừng cập nhật 5 giây hoặc GOFA gửi trạng thái mute. Giữ chế độ tắt tiếng toàn máy. Khi có âm thanh, riêng mẫu B dùng mức tối đa, không ghi lại cài đặt âm lượng. Nhắc thuốc và báo thức vẫn được ưu tiên.
- Độ trễ thực tế còn phụ thuộc điện thoại, BLE và bộ đệm loa.

## Chẩn đoán qua Wi-Fi

Bấm **Thoát**, đợi Wi-Fi kết nối lại rồi thử thời tiết, AQI và **Tìm bản mới**. Mở **Cài đặt → Cập nhật → Mở Web OTA**. Trên máy tính cùng mạng, dùng PowerShell với địa chỉ hiển thị trên CYD, chỉ lấy phần `http://` và IP. Đọc trước khi khởi động lại để giữ số liệu của phiên vừa thử.

```powershell
$base = Read-Host "Địa chỉ gốc của CYD"
(Invoke-WebRequest "$base/").Headers['X-DeskBuddy-Health']
```

Sau khi thử HUD và bấm Thoát, `rx` cho biết số bản tin tổng cộng và số bản tin tốc độ đọc được. `idle` là số giây từ bản tin cuối và từ tốc độ cuối đến lúc thoát. Chỉ lưu số đếm trong RAM.

Trên CYD, LVGL dùng vùng riêng 26 KiB. Trang vượt mức này dùng thêm heap của ESP-IDF và trả lại khi giải phóng đối tượng. Mục đích là tăng RAM trống cho TLS khi ở Home. Để kiểm tra sau khi thoát HUD, đọc trường `ble` dạng hex trong header bên dưới. Bit 0, 1, 2, 3, 8, 9 ứng với gói đã giải mã trên 3030, 3031, 3032, 3033, 3038, 3039. Các bit tương ứng cộng thêm 16 biểu thị có gói bị từ chối. Cờ tự xóa khi khởi động lại.

Trong 5 phút người dùng mở Web OTA, phản hồi GET / trên mạng nội bộ có header `X-DeskBuddy-Health`. Bộ số `w` và `a` lần lượt ghi HTTP, lỗi TLS, lỗi JSON, heap trống và khối lớn nhất trước yêu cầu. `ok` cho biết dự báo và AQI còn hạn, `gh` ghi HTTP, lỗi TLS và lỗi JSON của Check update. `fail` là số byte của lần cấp phát thất bại gần nhất. `hud` bằng 1 nếu BLE đã chạy, -4 khi tác vụ mạng từ chối và -5 nếu BLE không khởi động được. Không ghi thông tin Wi-Fi, địa chỉ thiết bị, vị trí hoặc nội dung dẫn đường vào header.

## Build và kiểm tra

Firmware ghép tiền tố `00002a60-0000-1000-8000` theo [cấu hình GOFA của Kamoji](https://docs.kamoji.bot/docs/apps/examples/#gofa-hud) với MAC Bluetooth của từng bo. Có thể thay `GOFA_UUID_PREFIX` trong `include/gofa.local.h` để thử cục bộ. Xem [bộ giải mã](../src/gofa_wire.h) để đối chiếu các trường Protobuf.

Dùng môi trường `desk-buddy-gofa-test` trong `platformio.gofa.ini` cho CYD JC2432W328C. Không cần thẻ nhớ. Môi trường desk-buddy-gofa-panel chỉ dùng để thử riêng màn hình và BLE. Không dùng nó để thay firmware DeskBuddy.

Chạy tests/host/gofa_tones.cpp, tests/host/policies.cpp, các bài thử Python và tools/gofa_check.py trước khi ký. Mỗi ô OTA chứa tối đa 1.966.080 byte gồm 134 byte chữ ký và thông tin đi kèm. Kiểm tra lại dung lượng sau mỗi lần build. Trên bo thật cần thử thời tiết, AQI, Check update trước và sau khi vào HUD, ngắt BLE giữa cảnh báo, kiểm tra báo thức và theo dõi heap.
