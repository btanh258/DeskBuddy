# Thiết lập DeskBuddy

## Phần cứng

Cấu hình mặc định là **JC2432W328C**, ESP32-WROOM-32, flash 4 MB, TFT ST7789, cảm ứng điện dung CST816/CST820 và loa trên GPIO 26.

| Phần cứng | Chân |
| --- | --- |
| TFT HSPI | MOSI 13, MISO 12, SCK 14, CS 15, DC 2 |
| Đèn nền ST7789 | GPIO 27 |
| Cảm ứng I2C | SDA 33, SCL 32, RST 25, địa chỉ 0x15 |
| Cảm ứng XPT2046 dự phòng | CLK 25, MOSI 32, MISO 39, CS 33, IRQ 36 |
| Loa | GPIO 26 |

Nếu board thực tế dùng ILI9341, thay `-DST7789_2_DRIVER=1` bằng `-DILI9341_2_DRIVER=1` trong env `desk-buddy-cyd` và bỏ hai dòng `TFT_WIDTH` / `TFT_HEIGHT`. Firmware chọn đèn nền GPIO 21 cho driver này. Nạp qua USB lần đầu để PlatformIO ghi cả bootloader và bảng phân vùng.

## Mạng và dữ liệu

Ở lần cài đầu, kết nối mạng **DeskBuddy-Setup** và dùng trang cấu hình Wi-Fi của thiết bị. Wi-Fi đã lưu được dùng lại khi khởi động. Có thể thêm `WIFI_SSID` và `WIFI_PASS` vào cấu hình riêng trước khi build.

Sao chép `include/config.h.example` thành `include/config.h`. Đặt IP của máy in và thiết bị Tuya theo mạng nhà, thêm khóa Tuya 16 ký tự, rồi build và nạp lại. Giữ file cấu hình riêng và file firmware đã build từ nó trên máy của bạn vì chúng có thể chứa thông tin đăng nhập. Đồng hồ cần NTP để báo thức và lịch thuốc chạy đúng giờ sau khi cấp nguồn.

## Cập nhật

Bản phát hành đi kèm binary CYD dùng cấu hình mẫu. Dùng PlatformIO qua USB nếu nạp lần đầu hoặc cần thay bảng phân vùng. Bản Wokwi dành cho mô phỏng.

- **Web OTA**. Trên thiết bị chọn **Settings → Update → Open web OTA**. Trong 5 phút, mở `http://<IP>/update` từ cùng mạng LAN, điền người dùng `deskbuddy` và mã đang hiện trên thiết bị, sau đó tải `firmware.bin` của env `desk-buddy-cyd` hoặc tệp `firmware-config-v1-cyd.bin` của bản phát hành công khai nếu thiết bị đã lưu cấu hình riêng. Dùng trên mạng LAN tin cậy vì địa chỉ này dùng HTTP.
- **GitHub OTA**. Chọn **Settings → Update → Check update** rồi **Install update** khi có bản mới tương thích. Tính năng này dùng cho CYD với driver ST7789 theo cấu hình phát hành. Kho mặc định là `btanh258/DeskBuddy`. Bản phát hành công khai cần có số phiên bản cao hơn và tệp `firmware-config-v1-cyd.bin`. [GitHub Releases](https://github.com/btanh258/DeskBuddy/releases)
- **Nâng cấp từ 1.5.0**. Firmware 1.5.0 tìm tệp `firmware.bin` khi kiểm tra GitHub, vì vậy lần nâng cấp này cần USB hoặc Web OTA. Nếu dùng cấu hình mẫu, có thể tải `firmware-config-v1-cyd.bin` của bản mới lên trang Web OTA. Nếu dùng cấu hình riêng, build bản mới với chính tệp `include/config.h` của bạn, nạp qua USB hoặc Web OTA, rồi cho DeskBuddy khởi động một lần để lưu cấu hình. Từ 1.5.2, GitHub OTA có thể cài các bản công khai tương thích có số phiên bản cao hơn và đọc lại cấu hình đã lưu. Khi cần đổi cấu hình riêng, biên dịch và nạp bản có `config.h` mới. Xóa toàn bộ flash sẽ xóa cả cấu hình đã lưu.
- Có thể đặt `GITHUB_OWNER` và `GITHUB_REPO` trong `include/config.h` để dùng kho công khai khác. Để trống cả hai giá trị để tắt GitHub OTA.

## Máy lọc không khí Xiaomi

**Conditions → Purifier 4** đọc dữ liệu qua LAN từ Xiaomi Smart Air Purifier 4 (model `zhimi.airp.mb5`). **On · Auto** nghĩa là máy đang bật ở chế độ tự động. Chạm ô trạng thái để bật hoặc tắt nguồn. DeskBuddy đọc lại cả trạng thái nguồn lẫn chế độ sau khi gửi lệnh.

Điền `PURIFIER_IP` và `PURIFIER_TOKEN` vào `include/config.h` riêng. Có thể đặt `PURIFIER_NAME` cho tên tab và `PURIFIER_DEVICE_ID` để xác minh ID thiết bị. Để ID bằng 0 nếu chưa biết. PM2.5 của cảm biến trong nhà được hiển thị riêng với AQI ngoài trời.

Build một bản cục bộ có cấu hình riêng, nạp qua USB hoặc Web OTA rồi khởi động một lần. Firmware ghi cấu hình máy lọc thành một mục NVS riêng và giữ định dạng cấu hình Wi-Fi, máy in, Tuya hiện tại. Các bản GitHub OTA sau đọc lại dữ liệu đã lưu. Bản tải công khai dùng cấu hình mẫu với thông tin máy lọc để trống.
