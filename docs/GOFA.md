# Thử GOFA trên DeskBuddy 2.6.5

Bản thử dựa trên DeskBuddy 2.6.4, dùng kênh **Pre-release** trên GitHub. Trong **Settings → Update → Open web OTA**, mở địa chỉ hiển thị từ máy tính hoặc điện thoại cùng mạng rồi gửi tệp `firmware.bin` đã ký. Chức năng **Check update** chỉ tìm bản ổn định. Sau khi cài bản thử, lần cập nhật tiếp theo qua OTA cần phiên bản cao hơn 2.6.5. Giữ bản cũ nếu cần dùng chức năng mạng liên tục khi mở HUD thật.

[Mở demo ngoại tuyến](gofa-demo.html) bằng trình duyệt. Giữ biểu tượng Home ở giữa thanh dưới, chọn một tình huống rồi bấm **Thoát**. Chọn **Quá tốc độ · có âm thanh** để nghe mẫu B. Chọn **Dẫn đường**, **Ngừng cập nhật** hoặc **Thoát** để dừng. MAC trong demo là ví dụ. Hình Home dùng ảnh minh họa sẵn có của dự án. Cảnh HUD là ảnh kết xuất từ LVGL bằng dữ liệu mô phỏng.

## Xin cấu hình từ GOFA

Liên hệ qua Zalo trên [trang GOFA](https://gofa.vn/) hoặc hotline 0908 665 965. Có thể hỏi trước khi đăng ký MAC.

> Chào GOFA, mình muốn tự làm một HUD cho xe cá nhân bằng ESP32, kết nối ứng dụng GOFA qua BLE. GOFA có hỗ trợ đăng ký một thiết bị DIY không? Cho mình xin tiền tố UUID quảng bá, file .proto cho các bản tin HUD hoặc bảng số trường và kiểu dữ liệu, đơn vị và chu kỳ gửi tốc độ, đơn vị khoảng cách đến biển báo và mẫu gói tin để kiểm thử. Mình có cần đăng ký MAC trước khi nhận cấu hình không? Kết nối HUD có cần GOFA Pro hay mất phí riêng sau thời gian dùng thử không?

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

[Nghe mẫu B ở mức 100%](gofa-alert-B-rapid.wav). Hai tiếng bíp 1.047 Hz, mỗi tiếng dài 90 ms, cách nhau 85 ms. Sau 135 ms nghỉ, cụm tiếp theo bắt đầu. Mỗi chu kỳ dài 400 ms. Tệp mẫu có tám chu kỳ. Thiết bị tự tổng hợp âm bằng bộ phát sẵn có, không đọc WAV từ thẻ nhớ.

- Khi đã biết giới hạn, HUD so sánh tốc độ mới nhất với giới hạn đó. Ví dụ, 61 km/h ở đoạn cho phép 60 sẽ phát ngay. Về 60 hoặc thấp hơn sẽ gửi lệnh ngắt ở vòng xử lý giao diện tiếp theo. Nếu chưa có giới hạn, HUD chỉ dựa vào cờ quá tốc độ mới nhận từ GOFA, kèm tốc độ hợp lệ.
- Dừng khi thoát, mất kết nối, tốc độ ngừng cập nhật 5 giây hoặc GOFA gửi trạng thái mute. Giữ chế độ tắt tiếng toàn máy. Khi có âm thanh, riêng mẫu B dùng mức tối đa, không ghi lại cài đặt âm lượng. Nhắc thuốc và báo thức vẫn được ưu tiên.
- Các giá trị và thời hạn trên dành cho bản thử. Cần đối chiếu nhịp gửi, mã biển báo và quy ước mute bằng gói tin đã xác nhận. Độ trễ thực còn phụ thuộc điện thoại, BLE và bộ đệm loa.

## Hoạt động trên DeskBuddy

Mã thử ở nhánh codex/gofa-hud từ 49c693c. Môi trường tích hợp là desk-buddy-gofa-test trong platformio.gofa.ini. Bản mặc định trong platformio.ini và partitions.csv giữ nguyên.

1. Nhấn giữ Home để mở HUD. Khi thiếu cấu hình GOFA, chỉ hiện MAC và giữ Wi-Fi. Không quảng bá UUID giả.
2. Khi đã cấu hình, tác vụ mạng chờ giao dịch đang chạy kết thúc. Yêu cầu bị từ chối nếu OTA, trang cấu hình mạng hoặc thao tác cần xác nhận đang hoạt động. Khi vào HUD, Wi-Fi và đồng bộ mạng tạm ngừng để nhường bộ nhớ cho BLE. Màn hình giữ sáng.
3. Nhấn **Thoát** để dừng âm và BLE, về Home và khởi động lại Wi-Fi với cấu hình trước đó. Không cần chuyển phân vùng hoặc khởi động lại. Các chức năng cần mạng phải đợi kết nối lại.
4. Môi trường desk-buddy-gofa-panel chỉ dành cho thử riêng màn hình và BLE. Không dùng môi trường này để thay firmware DeskBuddy.

## Đo dung lượng và kiểm tra

Số đo bên dưới lấy từ bản thử chưa ký trên nền 2.6.4 bằng SDK ESP-IDF 5.5.5 của Arduino ESP32 3.3.12. Cần đúng khóa công khai OTA của bo trong include/ota_public_key.local.h khi đo. Công cụ kiểm tra từ chối kết quả thiếu khóa. Không cần khóa riêng.

```powershell
$build = '.pio/build/desk-buddy-gofa-test'
pio run -c platformio.gofa.ini -e desk-buddy-gofa-test -t "$build/firmware.elf" -j 10
& "$env:USERPROFILE/.platformio/packages/tool-esptool/esptool.exe" --chip esp32 elf2image --flash-mode dio --flash-freq 40m --flash-size 4MB -o .pio/gofa-size-only.bin "$build/firmware.elf"
python tools/gofa_check.py .pio/gofa-size-only.bin
python -m unittest discover -s tests
```

| Phép đo trên bản thử | Byte |
| --- | ---: |
| Ảnh ứng dụng | 1.960.944 |
| Dự phòng phần ký OTA | 134 |
| Tổng dự kiến | 1.961.078 |
| Mỗi ô OTA hiện có | 1.966.080 |
| Còn trống mỗi ô | 5.002 |

- Bản thử liên kết thành công sau khi chuyển vùng LVGL 44 KiB sang cấp phát sớm trong RAM nội, tối ưu liên kết, dùng BLE ngoại vi một kết nối, thu gọn phông và chuyển một số hàm FreeRTOS sang flash theo [danh sách ESP-IDF](https://github.com/espressif/esp-idf/blob/v5.5.5/components/freertos/linker.lf). Không thay SDK cài trên máy. Chỉ dùng cấu hình này trên CYD ESP32 không PSRAM đã nêu.
- Đã kiểm tra 11 bài thử Python. tests/host/gofa_tones.cpp chạy bằng C++17 có assert, kiểm tra chuyển phiên, tốc độ, mute, lặp và tràn bộ đếm. tests/host/gofa_preview.cpp dùng LVGL 8.3.11 và dữ liệu mô phỏng. Sáu ảnh HUD và toàn bộ bitmap cùng độ rộng từng cặp ký tự được giữ lại khớp với phông gốc.
- Phần trống nhỏ. Đo lại khi thêm cấu hình thật, cập nhật thư viện hoặc thay đổi bộ giải mã. Không nạp tệp đo. Workflow GOFA preview dùng thẻ `gofa-vX.Y.Z` để build và ký riêng bản thử, không thay thế bản ổn định.
- src/gofa_wire.h dùng số trường Protobuf giả định để kiểm thử. Chỉ đặt GOFA_UUID_PREFIX (23 ký tự, không có dấu gạch cuối) và GOFA_WIRE_CONFIRMED trong include/gofa.local.h sau khi xác nhận tài liệu và sửa bộ giải mã. Chưa kiểm tra bằng app GOFA hay phần cứng thật.
- Trước khi phát hành, thử trên bo khi xe đang đỗ với dữ liệu mô phỏng. Đo lượng heap còn trống và khối trống lớn nhất khi khởi động, vào và thoát HUD nhiều lần. Kiểm tra nhận lại mạng, báo thức, dịch vụ nền, OTA qua web và GitHub, cả khi ngắt BLE giữa lúc cảnh báo.
